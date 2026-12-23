#!/usr/bin/env bash
set -euo pipefail

# Download GigaEdge voice-assistant models listed in models/manifest.yaml.
# Download-time only; runtime has no Python dependency.
#
# Usage:
#   ./scripts/fetch_models.sh [--models-root models] [--revision <hf-commit>] [--dry-run]
#
# Notes:
# - Pins should be set via --revision or by editing models/manifest.yaml before a release.
# - Requires: python3 and `huggingface_hub` (see requirements.txt), or the `hf` CLI.
# - This script does not guess missing filenames/revisions; it fails loudly when unresolved.

MODELS_ROOT="models"
REVISION=""
ONLY=""
DRY_RUN=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    --models-root) MODELS_ROOT="$2"; shift 2 ;;
    --revision) REVISION="$2"; shift 2 ;;
    --only) ONLY="$2"; shift 2 ;;
    --dry-run) DRY_RUN=1; shift ;;
    -h|--help) sed -n '1,40p' "$0"; exit 0 ;;
    *) echo "Unknown arg: $1" >&2; exit 2 ;;
  esac
done

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MANIFEST="$ROOT_DIR/models/manifest.yaml"
PYTHON_BIN="${PYTHON_BIN:-python3}"

if [[ ! -f "$MANIFEST" ]]; then
  echo "Manifest not found: $MANIFEST" >&2
  exit 2
fi

if ! command -v "$PYTHON_BIN" >/dev/null 2>&1; then
  echo "python3 is required" >&2
  exit 2
fi

# Emit a download plan from the manifest (no YAML dep; uses the checker parser).
PLAN_JSON="$($PYTHON_BIN - <<'PY' "$MANIFEST" "$ROOT_DIR"
import json, sys, pathlib
root = pathlib.Path(sys.argv[2])
sys.path.insert(0, str(root / 'scripts'))
from check_manifest import load_manifest
m = load_manifest(pathlib.Path(sys.argv[1]))
items = []
for e in m.get('models', []):
    items.append({
        'role': e.get('role'),
        'source_repo': e.get('source_repo'),
        'source_path': e.get('source_path'),
        'target_path': e.get('target_path') or e.get('role'),
        'revision': e.get('revision'),
        'required': e.get('required', True),
        'size_bytes': e.get('size_bytes'),
    })
print(json.dumps(items, ensure_ascii=False))
PY
)"

echo "Download plan (manifest: $MANIFEST)"
echo "$PLAN_JSON" | "$PYTHON_BIN" -m json.tool

if [[ "$DRY_RUN" -eq 1 ]]; then
  echo "Dry run: no downloads performed."
  exit 0
fi

if ! "$PYTHON_BIN" -c "import huggingface_hub" >/dev/null 2>&1; then
  echo "huggingface_hub is not installed. Install download deps: python3 -m pip install -r requirements.txt" >&2
  exit 2
fi

"$PYTHON_BIN" - <<'PY' "$PLAN_JSON" "$ROOT_DIR" "$MODELS_ROOT" "$REVISION" "$ONLY"
import json, os, pathlib, shutil, sys
from huggingface_hub import snapshot_download, hf_hub_download

plan = json.loads(sys.argv[1])
root = pathlib.Path(sys.argv[2])
models_root = root / sys.argv[3]
cli_rev = sys.argv[4] or None
only = set(sys.argv[5].split(',')) if len(sys.argv) > 5 and sys.argv[5] else None
staging = models_root / '.staging'

for item in plan:
    role = item['role']
    if only is not None and role not in only:
        print(f"SKIP {role} (not in --only)")
        continue
    repo = item['source_repo']
    source_path = item['source_path']
    target_path = item['target_path']
    revision = cli_rev or item.get('revision')
    if not revision:
        raise SystemExit(f"ERROR: revision not pinned for role={role} repo={repo}. Pass --revision or set revision in models/manifest.yaml")
    target = models_root / target_path
    target.mkdir(parents=True, exist_ok=True)
    # Heuristic: path with file extension => file; else directory snapshot allow_patterns.
    if pathlib.Path(source_path).suffix:
        print(f"Downloading file {repo}:{source_path}@{revision} -> {target}")
        hf_hub_download(repo_id=repo, filename=source_path, revision=revision, local_dir=str(target))
    else:
        allow = [f"{source_path}/**"]
        stage_dir = staging / role
        if stage_dir.exists():
            shutil.rmtree(stage_dir)
        print(f"Downloading dir {repo}:{source_path}@{revision} -> {stage_dir}")
        snapshot_download(repo_id=repo, revision=revision, local_dir=str(stage_dir), allow_patterns=allow)
        src = stage_dir / source_path
        if not src.is_dir():
            raise SystemExit(f"ERROR: expected directory {src} not found after download of {repo}:{source_path}")
        if target.exists():
            shutil.rmtree(target)
        shutil.move(str(src), str(target))
        shutil.rmtree(stage_dir, ignore_errors=True)
    print(f"OK {role} -> {target}")

staging.rmdir() if staging.is_dir() and not any(staging.iterdir()) else None
print('All downloads completed. Verify with: python3 scripts/check_manifest.py --models-root', models_root)
PY
