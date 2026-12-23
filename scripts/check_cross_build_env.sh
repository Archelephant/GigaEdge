#!/usr/bin/env bash
set -euo pipefail

# Preflight the linux_aarch64 cross-build environment on the stand.
# Usage: GIGA_EDGE_SYSROOT=/path/to/sysroot ./scripts/check_cross_build_env.sh

missing=()
need_cmds=(cmake git python3 file tar curl aarch64-linux-gnu-gcc aarch64-linux-gnu-g++ aarch64-linux-gnu-ar aarch64-linux-gnu-ranlib)
want_cmds=(ninja git-lfs qemu-aarch64 doxygen clang-tidy)

for c in "${need_cmds[@]}"; do
  if ! command -v "$c" >/dev/null 2>&1; then
    missing+=("$c")
  fi
done

echo "Cross-build environment check ($(hostname), $(uname -m), $(uname -s))"
echo "Required tools:"
for c in "${need_cmds[@]}"; do
  printf '  %-28s %s\n' "$c" "$(command -v "$c" || echo MISSING)"
done
echo "Recommended tools (gates/tests):"
for c in "${want_cmds[@]}"; do
  printf '  %-28s %s\n' "$c" "$(command -v "$c" || echo MISSING)"
done

sysroot="${GIGA_EDGE_SYSROOT:-}"
if [[ -z "$sysroot" ]]; then
  echo "  GIGA_EDGE_SYSROOT            UNSET (required for Pi OS sysroot unless compiler sysroot is sufficient)"
  missing+=("GIGA_EDGE_SYSROOT")
elif [[ ! -d "$sysroot" ]]; then
  echo "  GIGA_EDGE_SYSROOT            MISSING DIR: $sysroot"
  missing+=("GIGA_EDGE_SYSROOT(dir)")
else
  echo "  GIGA_EDGE_SYSROOT            OK: $sysroot"
fi

if command -v python3 >/dev/null 2>&1; then
  if python3 -c "import huggingface_hub" >/dev/null 2>&1; then
    echo "  huggingface_hub (download)   OK"
  else
    echo "  huggingface_hub (download)   MISSING: python3 -m pip install --user -r requirements.txt"
  fi
fi

if [[ "${#missing[@]}" -gt 0 ]]; then
  echo "FAIL: missing ${#missing[@]} requirement(s): ${missing[*]}" >&2
  echo "Install interactively on the stand (see docs/cross-build.md)." >&2
  exit 2
fi
echo "PASS: cross-build prerequisites present"
