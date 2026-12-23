#!/usr/bin/env bash
set -euo pipefail

# Unprivileged local toolchain setup for the x86 cross-build stand (no sudo).
# Downloads Ubuntu .deb packages into ~/.local-cross and extracts them under
# ~/.local-cross/root, plus pip-installs cmake/ninja into ~/.local/bin.
#
# Usage: ./scripts/setup_stand_local.sh
# Then:  export PATH="$HOME/.local/bin:$HOME/.local-cross/root/usr/bin:$PATH"

LOCAL="$HOME/.local-cross"
DEBS="$LOCAL/debs"
ROOT="$LOCAL/root"
mkdir -p "$DEBS" "$ROOT"

echo "==> Installing cmake/ninja into ~/.local/bin (user site)"
python3 -m pip install --user --break-system-packages cmake ninja

packages=(
  gcc-15-aarch64-linux-gnu-base
  gcc-15-cross-base
  gcc-aarch64-linux-gnu
  g++-aarch64-linux-gnu
  cpp-15-aarch64-linux-gnu
  gcc-15-aarch64-linux-gnu
  g++-15-aarch64-linux-gnu
  binutils-aarch64-linux-gnu
  libc6-arm64-cross
  libc6-dev-arm64-cross
  linux-libc-dev-arm64-cross
  libgcc-15-dev-arm64-cross
  libstdc++-15-dev-arm64-cross
  libgcc-s1-arm64-cross
  libstdc++6-arm64-cross
  libatomic1-arm64-cross
  libgomp1-arm64-cross
  libasan8-arm64-cross
  liblsan0-arm64-cross
  libtsan2-arm64-cross
  libubsan1-arm64-cross
  libhwasan0-arm64-cross
  libitm1-arm64-cross
  libgmp10 libisl23 libmpc3 libmpfr6 libzstd1
)

echo "==> Downloading ${#packages[@]} cross-toolchain packages"
(cd "$DEBS" && apt-get download "${packages[@]}")

echo "==> Extracting into $ROOT"
for deb in "$DEBS"/*.deb; do
  dpkg-deb -x "$deb" "$ROOT"
done

mkdir -p "$HOME/.local/bin"
for tool in "$ROOT"/usr/bin/aarch64-linux-gnu-*; do
  ln -sf "$tool" "$HOME/.local/bin/$(basename "$tool")"
done

echo "==> Smoke-testing the cross compiler"
cat > "$LOCAL/smoke.cpp" <<'EOF'
#include <cstdio>
int main() { std::printf("cross ok\n"); return 0; }
EOF
export PATH="$HOME/.local/bin:$ROOT/usr/bin:$PATH"
export LD_LIBRARY_PATH="$ROOT/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
aarch64-linux-gnu-g++ --sysroot="${GIGA_EDGE_SYSROOT:-$ROOT}" "$LOCAL/smoke.cpp" -o "$LOCAL/smoke"
file "$LOCAL/smoke"

echo
echo "Add to your shell profile / build environment:"
echo "  export PATH=\"\$HOME/.local/bin:\$HOME/.local-cross/root/usr/bin:\$PATH\""
echo "  export LD_LIBRARY_PATH=\"\$HOME/.local-cross/root/usr/lib/x86_64-linux-gnu:\$LD_LIBRARY_PATH\""
echo "  export GIGA_EDGE_SYSROOT=\"\$HOME/.local-cross/trixie-sysroot\"   # Debian 13 trixie aarch64 sysroot"
