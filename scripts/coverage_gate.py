#!/usr/bin/env python3
"""Coverage gate for GigaEdge project code (task 1.10).

Uses gcov JSON output. Excludes paths matching tests/coverage-exclusions.txt.
Enforces minimums (defaults: 100% functions, 80% lines, 70% branches).
"""
from __future__ import annotations

import argparse
import fnmatch
import json
import subprocess
import sys
from pathlib import Path


def load_exclusions(path: Path) -> list[str]:
    patterns: list[str] = []
    if not path.exists():
        return patterns
    for line in path.read_text(encoding='utf-8').splitlines():
        line = line.strip()
        if not line or line.startswith('#'):
            continue
        patterns.append(line)
    return patterns


def is_excluded(path: str, patterns: list[str], project_root: Path | None = None) -> bool:
    norm = path.replace('\\', '/')
    if any(fnmatch.fnmatch(norm, pat) for pat in patterns):
        return True
    if project_root is None:
        return False
    root = project_root.resolve()
    p = Path(path)
    # Absolute paths: include only files physically under project root.
    if p.is_absolute():
        try:
            rp = p.resolve()
            rp.relative_to(root)
        except Exception:
            return True
        # Exclude build/deps dirs inside root too.
        rel = rp.relative_to(root).as_posix()
        if rel.startswith('build/') or rel.startswith('third_party/') or rel.startswith('.git/'):
            return True
        return False
    # Relative paths from gcov are ambiguous (often dep sources). Include only known project dirs.
    rel = norm.lstrip('./')
    if rel.startswith('app/'):
        candidate = (root / rel).resolve()
        try:
            candidate.relative_to(root)
            return False
        except Exception:
            return True
    return True


def run(cmd: list[str], cwd: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(cmd, cwd=str(cwd), text=True, capture_output=True)


def collect_gcda(build_dir: Path) -> list[Path]:
    return sorted(build_dir.rglob('*.gcda'))


def parse_gcov_json_files(build_dir: Path) -> list[dict]:
    files = []
    for p in sorted(build_dir.rglob('*.gcov.json.gz')):
        import gzip
        with gzip.open(p, 'rt', encoding='utf-8') as f:
            files.append(json.load(f))
    # also plain json
    for p in sorted(build_dir.rglob('*.gcov.json')):
        files.append(json.loads(p.read_text(encoding='utf-8')))
    return files


def summarize(records: list[dict], patterns: list[str], project_root: Path | None = None) -> tuple[dict, list[dict], list[str]]:
    totals = {'functions_found': 0, 'functions_hit': 0, 'lines_found': 0, 'lines_hit': 0, 'branches_found': 0, 'branches_hit': 0}
    included = []
    excluded = []
    for rec in records:
        for f in rec.get('files', []):
            name = f.get('file', '')
            if is_excluded(name, patterns, project_root):
                excluded.append(name)
                continue
            included.append(f)
            for fn in f.get('functions', []):
                totals['functions_found'] += 1
                totals['functions_hit'] += 1 if fn.get('execution_count', 0) > 0 else 0
            for line in f.get('lines', []):
                totals['lines_found'] += 1
                totals['lines_hit'] += 1 if line.get('count', 0) > 0 else 0
                for br in line.get('branches', []):
                    totals['branches_found'] += 1
                    totals['branches_hit'] += 1 if br.get('count', 0) > 0 else 0
    return totals, included, excluded


def pct(hit: int, found: int) -> float:
    return 100.0 if found == 0 else (hit * 100.0 / found)


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('--build-dir', required=True)
    ap.add_argument('--gcov', default='gcov')
    ap.add_argument('--exclusions', default='tests/coverage-exclusions.txt')
    ap.add_argument('--min-functions', type=float, default=100.0)
    ap.add_argument('--min-lines', type=float, default=80.0)
    ap.add_argument('--min-branches', type=float, default=70.0)
    ap.add_argument('--json-out', default=None)
    args = ap.parse_args(argv)

    build_dir = Path(args.build_dir).resolve()
    patterns = load_exclusions(Path(args.exclusions))
    gcda_files = collect_gcda(build_dir)
    if not gcda_files:
        print('No .gcda files found. Did you run tests with coverage enabled?', file=sys.stderr)
        return 2

    # Generate gcov JSON reports
    tmp = build_dir / '_coverage_json'
    tmp.mkdir(parents=True, exist_ok=True)
    # clean old
    for old in tmp.glob('*.gcov.json*'):
        old.unlink()
    errors = []
    for gcda in gcda_files:
        cmd = [args.gcov, '--json-format', '--stdout', str(gcda)]
        res = run(cmd, tmp)
        if res.returncode != 0:
            # fallback: generate files
            cmd2 = [args.gcov, '--json-format', str(gcda)]
            res2 = run(cmd2, tmp)
            if res2.returncode != 0:
                errors.append(f'gcov failed for {gcda}: {res2.stderr.strip()}')
            continue
        # stdout mode may produce one or multiple JSON objects; save
        out = res.stdout.strip()
        if out:
            (tmp / (gcda.stem + '.gcov.json')).write_text(out, encoding='utf-8')

    records = parse_gcov_json_files(tmp)
    if not records:
        # fallback: try per-gcda file generation
        for gcda in gcda_files:
            run([args.gcov, '--json-format', str(gcda)], tmp)
        records = parse_gcov_json_files(tmp)
    if not records:
        print('No gcov JSON records produced.', file=sys.stderr)
        for e in errors:
            print(e, file=sys.stderr)
        return 2

    totals, included, excluded = summarize(records, patterns, Path.cwd().resolve())
    funcs = pct(totals['functions_hit'], totals['functions_found'])
    lines = pct(totals['lines_hit'], totals['lines_found'])
    branches = pct(totals['branches_hit'], totals['branches_found'])

    failures = []
    if funcs + 1e-9 < args.min_functions:
        failures.append(f'functions {funcs:.2f}% < {args.min_functions:.2f}%')
    if lines + 1e-9 < args.min_lines:
        failures.append(f'lines {lines:.2f}% < {args.min_lines:.2f}%')
    if branches + 1e-9 < args.min_branches:
        failures.append(f'branches {branches:.2f}% < {args.min_branches:.2f}%')

    report = {
        'ok': not failures,
        'totals': totals,
        'percent': {'functions': funcs, 'lines': lines, 'branches': branches},
        'thresholds': {'functions': args.min_functions, 'lines': args.min_lines, 'branches': args.min_branches},
        'excluded_patterns': patterns,
        'excluded_files': sorted(set(excluded)),
        'included_files': sorted(set(f.get('file', '') for f in included)),
        'failures': failures,
        'gcda_count': len(gcda_files),
    }

    print('Coverage report')
    print(f'  gcda files: {len(gcda_files)}')
    print(f'  exclusions: {patterns}')
    print(f'  included files: {len(report["included_files"])}')
    for n in report['included_files']:
        print(f'    - {n}')
    print(f'  excluded files: {len(report["excluded_files"])} (showing up to 10)')
    for n in report['excluded_files'][:10]:
        print(f'    - {n}')
    print('  totals:')
    print(f"    functions: {totals['functions_hit']}/{totals['functions_found']} = {funcs:.2f}% (min {args.min_functions:.2f}%)")
    print(f"    lines:     {totals['lines_hit']}/{totals['lines_found']} = {lines:.2f}% (min {args.min_lines:.2f}%)")
    print(f"    branches:  {totals['branches_hit']}/{totals['branches_found']} = {branches:.2f}% (min {args.min_branches:.2f}%)")

    if args.json_out:
        Path(args.json_out).write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
        print(f'  json: {args.json_out}')

    if failures:
        print('COVERAGE GATE FAILED:')
        for f in failures:
            print(f' - {f}')
        return 1
    print('COVERAGE GATE PASSED')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
