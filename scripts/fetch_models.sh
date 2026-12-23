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
DRY_RUN=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    --models-root) MODELS_ROOT="$2"; shift 2 ;;
    --revision) REVISION="$2"; shift 2 ;;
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

"$PYTHON_BIN" - <<'PY' "$PLAN_JSON" "$ROOT_DIR" "$MODELS_ROOT" "$REVISION"
import json, os, pathlib, sys
from huggingface_hub import snapshot_download, hf_hub_download

plan = json.loads(sys.argv[1])
root = pathlib.Path(sys.argv[2])
models_root = root / sys.argv[3]
cli_rev = sys.argv[4] or None

for item in plan:
    role = item['role']
    repo = item['source_repo']
    source_path = item['source_path']
    revision = cli_rev or item.get('revision')
    if not revision:
        raise SystemExit(f"ERROR: revision not pinned for role={role} repo={repo}. Pass --revision or set revision in models/manifest.yaml")
    target = models_root / role
    target.mkdir(parents=True, exist_ok=True)
    # Heuristic: path with file extension => file; else directory snapshot allow_patterns.
    if pathlib.Path(source_path).suffix:
        print(f"Downloading file {repo}:{source_path}@{revision} -> {target}")
        hf_hub_download(repo_id=repo, filename=source_path, revision=revision, local_dir=target)
    else:
        allow = [f"{source_path}/*", source_path]
        print(f"Downloading dir {repo}:{source_path}@{revision} -> {target}")
        snapshot_download(repo_id=repo, revision=revision, local_dir=target, allow_patterns=allow)
    print(f"OK {role}")

print('All downloads completed. Verify with: python3 scripts/check_manifest.py --models-root', models_root)
PY
