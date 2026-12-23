#!/usr/bin/env python3
"""Validate models/manifest.yaml for freshness and expected sizes.

Checks (task 1.7):
- manifest schema basics
- last_updated is not older than policy.max_age_months relative to
  policy.source_date_reference (or today if absent)
- declared size_bytes is a positive int
- optional actual-size check: --models-root verifies files/dirs match size_bytes

Exit code 0 on success, 2 on validation failure.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import os
from pathlib import Path
import sys
from typing import Any

try:
    import yaml  # type: ignore
except Exception:  # pragma: no cover - fallback parser handles our subset
    yaml = None


def _parse_scalar(value: str) -> Any:
    v = value.strip()
    if v == "null":
        return None
    if v == "true":
        return True
    if v == "false":
        return False
    if v.startswith('"') and v.endswith('"'):
        return json.loads(v)
    if v.startswith("'") and v.endswith("'"):
        return v[1:-1]
    if v.isdigit() or (v.startswith('-') and v[1:].isdigit()):
        return int(v)
    return v


def _simple_yaml_load(text: str) -> Any:
    """Tiny YAML subset parser for this manifest (no external deps)."""
    # Handles dicts/lists with two-space indentation used in our manifest.
    root: dict[str, Any] = {}
    stack: list[tuple[int, Any]] = [(-1, root)]
    current_list_key: str | None = None
    lines = text.splitlines()
    i = 0
    while i < len(lines):
        raw = lines[i]
        i += 1
        if not raw.strip() or raw.lstrip().startswith('#'):
            continue
        indent = len(raw) - len(raw.lstrip(' '))
        line = raw.strip()
        while len(stack) > 1 and indent <= stack[-1][0]:
            stack.pop()
        parent = stack[-1][1]
        if line.startswith('- '):
            if not isinstance(parent, list):
                raise ValueError(f"list item outside list: {raw}")
            item_text = line[2:]
            if ':' in item_text:
                k, v = item_text.split(':', 1)
                item: dict[str, Any] = {k.strip(): _parse_scalar(v) if v.strip() else None}
                # consume following indented properties of same list item
                while i < len(lines):
                    nxt = lines[i]
                    if not nxt.strip() or nxt.lstrip().startswith('#'):
                        i += 1
                        continue
                    nindent = len(nxt) - len(nxt.lstrip(' '))
                    nline = nxt.strip()
                    if nindent <= indent:
                        break
                    if nline.startswith('- '):
                        break
                    if ':' not in nline:
                        raise ValueError(f"unsupported line: {nxt}")
                    k2, v2 = nline.split(':', 1)
                    item[k2.strip()] = _parse_scalar(v2)
                    i += 1
                parent.append(item)
                # allow nested structures under item by pushing if needed
                continue
            else:
                parent.append(_parse_scalar(item_text))
                continue
        if ':' not in line:
            raise ValueError(f"unsupported line: {raw}")
        k, v = line.split(':', 1)
        key = k.strip()
        val = v.strip()
        if val == '':
            # Look ahead: list or dict
            j = i
            child: Any = {}
            while j < len(lines):
                nxt = lines[j]
                if not nxt.strip() or nxt.lstrip().startswith('#'):
                    j += 1
                    continue
                nindent = len(nxt) - len(nxt.lstrip(' '))
                if nindent <= indent:
                    break
                child = [] if nxt.strip().startswith('- ') else {}
                break
            if isinstance(parent, list):
                raise ValueError(f"mapping key inside list item improperly placed: {raw}")
            parent[key] = child
            stack.append((indent, child))
        else:
            if isinstance(parent, list):
                raise ValueError(f"mapping key in list: {raw}")
            parent[key] = _parse_scalar(val)
    return root


def load_manifest(path: Path) -> dict[str, Any]:
    text = path.read_text(encoding='utf-8')
    data = yaml.safe_load(text) if yaml is not None else _simple_yaml_load(text)
    if not isinstance(data, dict):
        raise ValueError("manifest root must be a mapping")
    return data


def parse_date(value: str, field: str) -> dt.date:
    try:
        return dt.date.fromisoformat(str(value))
    except Exception as e:
        raise ValueError(f"{field} must be ISO date YYYY-MM-DD, got {value!r}") from e


def months_old(date: dt.date, ref: dt.date) -> int:
    return (ref.year - date.year) * 12 + (ref.month - date.month) - (1 if ref.day < date.day else 0)


def path_size_bytes(path: Path) -> int:
    if path.is_file():
        return path.stat().st_size
    total = 0
    for p in sorted(path.rglob('*')):
        if p.is_file():
            total += p.stat().st_size
    return total


def validate(manifest: dict[str, Any], models_root: Path | None = None, roles: set[str] | None = None) -> list[str]:
    errors: list[str] = []
    if manifest.get('version') != 1:
        errors.append('version must be 1')
    policy = manifest.get('policy') or {}
    max_age = policy.get('max_age_months')
    if not isinstance(max_age, int) or max_age <= 0:
        errors.append('policy.max_age_months must be positive int')
        max_age = 12
    ref = parse_date(policy.get('source_date_reference', dt.date.today().isoformat()), 'policy.source_date_reference')
    tol = policy.get('size_tolerance_bytes', 0)
    if not isinstance(tol, int) or tol < 0:
        errors.append('policy.size_tolerance_bytes must be non-negative int')
        tol = 0

    models = manifest.get('models')
    if not isinstance(models, list) or not models:
        errors.append('models must be a non-empty list')
        return errors

    seen_roles: set[str] = set()
    for idx, m in enumerate(models):
        ctx = f'models[{idx}]'
        if not isinstance(m, dict):
            errors.append(f'{ctx} must be a mapping')
            continue
        role = m.get('role')
        if not isinstance(role, str) or not role:
            errors.append(f'{ctx}.role must be non-empty string')
        elif role in seen_roles:
            errors.append(f'{ctx}.role duplicate: {role}')
        else:
            seen_roles.add(role)
        for field in ('name', 'source_repo', 'source_path', 'license', 'format'):
            if not isinstance(m.get(field), str) or not m.get(field):
                errors.append(f'{ctx}.{field} must be non-empty string')
        lu = m.get('last_updated')
        try:
            d = parse_date(lu, f'{ctx}.last_updated')
            age = months_old(d, ref)
            if age > max_age:
                errors.append(f'{ctx} ({role}) is too old: {age} months > {max_age} (last_updated={lu}, ref={ref})')
            if d > ref:
                errors.append(f'{ctx} ({role}) last_updated is in the future relative to ref: {lu} > {ref}')
        except ValueError as e:
            errors.append(str(e))
        size = m.get('size_bytes')
        if not isinstance(size, int) or size <= 0:
            errors.append(f'{ctx}.size_bytes must be positive int')
        if not isinstance(m.get('required'), bool):
            errors.append(f'{ctx}.required must be bool')
        rev = m.get('revision')
        if rev is not None and (not isinstance(rev, str) or not rev.strip()):
            errors.append(f'{ctx}.revision must be null or non-empty string')

        if roles is not None and role not in roles:
            continue
        if models_root is not None and isinstance(role, str) and isinstance(m.get('source_path'), str) and isinstance(size, int):
            # Downloaded layout is <models_root>/<target_path or role>.
            candidate = models_root / str(m.get('target_path') or role)
            if not candidate.exists():
                if m.get('required', True):
                    errors.append(f'{ctx} ({role}) missing required model at {candidate}')
            else:
                actual = path_size_bytes(candidate)
                if abs(actual - size) > tol:
                    errors.append(
                        f'{ctx} ({role}) size mismatch: actual {actual} bytes != expected {size} bytes (tol {tol}) at {candidate}'
                    )
    return errors


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('--manifest', default='models/manifest.yaml')
    ap.add_argument('--models-root', default=None, help='If set, verify actual sizes under this root')
    ap.add_argument('--roles', default=None, help='Comma-separated role filter (e.g. for partial downloads)')
    ap.add_argument('--json', action='store_true', help='Emit JSON report')
    args = ap.parse_args(argv)

    manifest = load_manifest(Path(args.manifest))
    roles = set(args.roles.split(',')) if args.roles else None
    errors = validate(manifest, Path(args.models_root) if args.models_root else None, roles)
    report = {
        'manifest': args.manifest,
        'ok': not errors,
        'errors': errors,
        'model_count': len(manifest.get('models', []) if isinstance(manifest.get('models'), list) else []),
    }
    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
    else:
        if errors:
            print(f"Manifest validation FAILED ({len(errors)} error(s)):")
            for e in errors:
                print(f" - {e}")
        else:
            print(f"Manifest validation OK ({report['model_count']} models)")
    return 0 if not errors else 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
