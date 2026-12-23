#!/usr/bin/env bash
set -euo pipefail

# Preflight the linux_aarch64 cross-build environment on the stand.
# Usage: GIGA_EDGE_SYSROOT=/path/to/sysroot ./scripts/check_cross_build_env.sh
#
# Tools may be installed system-wide or under the unprivileged local prefix
# created by scripts/setup_stand_local.sh (~/.local/bin and ~/.local-cross/root/usr/bin).

export PATH="$HOME/.local/bin:$HOME/.local-cross/root/usr/bin:$PATH"
LOCAL_LIB="$HOME/.local-cross/root/usr/lib/x86_64-linux-gnu"
if [[ -d "$LOCAL_LIB" ]]; then
  export LD_LIBRARY_PATH="$LOCAL_LIB${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi

missing=()
need_cmds=(cmake git python3 file tar curl aarch64-linux-gnu-gcc aarch64-linux-gnu-g++ aarch64-linux-gnu-ar aarch64-linux-gnu-ranlib)
want_cmds=(ninja git-lfs qemu-aarch64 doxygen clang-tidy)

echo "Cross-build environment check ($(hostname), $(uname -m), $(uname -s))"
echo "Required tools:"
for c in "${need_cmds[@]}"; do
  if command -v "$c" >/dev/null 2>&1; then
    printf '  %-28s %s\n' "$c" "$(command -v "$c")"
  else
    printf '  %-28s MISSING\n' "$c"
    missing+=("$c")
  fi
done
echo "Recommended tools (gates/tests):"
for c in "${want_cmds[@]}"; do
  printf '  %-28s %s\n' "$c" "$(command -v "$c" || echo MISSING)"
done

sysroot="${GIGA_EDGE_SYSROOT:-}"
if [[ -z "$sysroot" ]]; then
  echo "  GIGA_EDGE_SYSROOT            UNSET (required; see scripts/setup_trixie_sysroot.sh)"
  missing+=("GIGA_EDGE_SYSROOT")
elif [[ ! -d "$sysroot/usr/lib/aarch64-linux-gnu" ]]; then
  echo "  GIGA_EDGE_SYSROOT            INVALID (no usr/lib/aarch64-linux-gnu): $sysroot"
  missing+=("GIGA_EDGE_SYSROOT(dir)")
else
  echo "  GIGA_EDGE_SYSROOT            OK: $sysroot"
  glibc="$(strings "$sysroot/lib/aarch64-linux-gnu/libc.so.6" | grep '^GLIBC_2.4' | sort -V | tail -1)"
  echo "  sysroot glibc                ${glibc:-unknown}"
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
  echo "Install on the stand with scripts/setup_stand_local.sh and scripts/setup_trixie_sysroot.sh." >&2
  exit 2
fi
echo "PASS: cross-build prerequisites present"
