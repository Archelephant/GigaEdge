#!/usr/bin/env bash
set -euo pipefail

# Cross-build the pinned GigaEdge SDK with our minimal voice-assistant preset.
# Run on the x86 cross-build/test stand (docs/cross-build.md).
#
# Usage:
#   GIGA_EDGE_SYSROOT=/path/to/pi-sysroot ./scripts/build_cross.sh [--dry-run] [--skip-tests]

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
SDK_DIR="$ROOT_DIR/third_party/giga-edge-sdk"
PRESET="$ROOT_DIR/cmake/presets/voice_assistant.cmake"
BUILD_SCRIPT="$SDK_DIR/tools/scripts/build_giga_edge.sh"

DRY_RUN=0
SKIP_TESTS=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --dry-run) DRY_RUN=1; shift ;;
    --skip-tests) SKIP_TESTS=1; shift ;;
    -h|--help) sed -n '1,30p' "$0"; exit 0 ;;
    *) echo "Unknown arg: $1" >&2; exit 2 ;;
  esac
done

if [[ ! -f "$BUILD_SCRIPT" ]]; then
  echo "SDK build script missing: $BUILD_SCRIPT (run git submodule update --init --recursive)" >&2
  exit 2
fi
if [[ ! -f "$PRESET" ]]; then
  echo "Preset missing: $PRESET" >&2
  exit 2
fi

if [[ "$DRY_RUN" -eq 0 ]]; then
  "$ROOT_DIR/scripts/check_cross_build_env.sh"
fi

# Tools may live in the unprivileged local prefix created by setup_stand_local.sh.
export PATH="$HOME/.local/bin:$HOME/.local-cross/root/usr/bin:$PATH"
# The unprivileged cross toolchain lives under ~/.local-cross/root; its binutils
# shared libraries are not in the system linker path.
LOCAL_ROOT="$HOME/.local-cross/root"
if [[ -d "$LOCAL_ROOT/usr/lib/x86_64-linux-gnu" ]]; then
  export LD_LIBRARY_PATH="$LOCAL_ROOT/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
# Debian trixie multiarch libs need --sysroot and an explicit -L for the Ubuntu
# cross linker scripts. Injecting these via compiler wrappers (rather than global
# CFLAGS/CXXFLAGS/LDFLAGS) keeps x86_64 host tools such as protoc/flatc unaffected
# while covering CMake deps and autotools deps (OpenSSL) alike.
# -include cstdint works around GCC 15 stricter header includes in pinned yaml-cpp.
if [[ -n "${GIGA_EDGE_SYSROOT:-}" && -d "$GIGA_EDGE_SYSROOT/usr/lib/aarch64-linux-gnu" ]]; then
  WRAPPER_DIR="$HOME/.local-cross/wrappers"
  mkdir -p "$WRAPPER_DIR"
  for tool in gcc g++; do
    real_tool="$LOCAL_ROOT/usr/bin/aarch64-linux-gnu-$tool"
    if [[ ! -x "$real_tool" ]]; then
      real_tool="$(command -v "aarch64-linux-gnu-$tool")"
    fi
    {
      echo '#!/usr/bin/env bash'
      echo "exec '$real_tool' --sysroot='$GIGA_EDGE_SYSROOT' -L'$GIGA_EDGE_SYSROOT/usr/lib/aarch64-linux-gnu' \"\$@\""
    } > "$WRAPPER_DIR/aarch64-linux-gnu-$tool"
    chmod +x "$WRAPPER_DIR/aarch64-linux-gnu-$tool"
  done
  export PATH="$WRAPPER_DIR:$PATH"
  export CXXFLAGS="-include cstdint ${CXXFLAGS:-}"
fi

args=(
  --target-os linux_aarch64
  --preset "$PRESET"
  --build-type Release
)
if [[ "$SKIP_TESTS" -eq 1 || "$DRY_RUN" -eq 1 ]]; then
  args+=(--skip-tests)
else
  args+=(--build-tests)
fi
if [[ "$DRY_RUN" -eq 1 ]]; then
  args+=(--dry-run)
fi

echo "Running: (cd $SDK_DIR && GIGA_EDGE_SYSROOT=${GIGA_EDGE_SYSROOT:-<unset>} $BUILD_SCRIPT ${args[*]})"
if [[ -n "${GIGA_EDGE_SYSROOT:-}" ]]; then
  (cd "$SDK_DIR" && GIGA_EDGE_SYSROOT="$GIGA_EDGE_SYSROOT" "$BUILD_SCRIPT" "${args[@]}")
else
  (cd "$SDK_DIR" && "$BUILD_SCRIPT" "${args[@]}")
fi
