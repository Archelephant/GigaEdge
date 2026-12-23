#!/usr/bin/env bash
set -euo pipefail

# Build an unprivileged Debian 13 (trixie) aarch64 sysroot on the x86 stand by
# downloading official Debian arm64 .deb packages and extracting them into
# ~/.local-cross/trixie-sysroot. Matches the Raspberry Pi OS glibc (2.41).
#
# Usage: ./scripts/setup_trixie_sysroot.sh
# Then:  export GIGA_EDGE_SYSROOT="$HOME/.local-cross/trixie-sysroot"

LOCAL="$HOME/.local-cross"
APT_DIR="$LOCAL/trixie-apt"
DEBS="$LOCAL/trixie-debs"
SYSROOT="$LOCAL/trixie-sysroot"
mkdir -p "$APT_DIR/lists/partial" "$DEBS" "$SYSROOT"

cat > "$APT_DIR/sources.list" <<'EOF'
deb [arch=arm64 trusted=yes] https://deb.debian.org/debian trixie main
deb [arch=arm64 trusted=yes] https://deb.debian.org/debian-security trixie-security main
EOF
: > "$APT_DIR/status"

APTOPTS=(
  -o "Dir::Etc::sourcelist=$APT_DIR/sources.list"
  -o "Dir::Etc::sourceparts=-"
  -o "Dir::State::lists=$APT_DIR/lists"
  -o "Dir::Cache=$APT_DIR/cache"
  -o "Dir::State::status=$APT_DIR/status"
  -o "APT::Architectures=arm64"
)

apt-get "${APTOPTS[@]}" update

seeds=(
  libc6-dev:arm64
  linux-libc-dev:arm64
  libstdc++-14-dev:arm64
  libgcc-14-dev:arm64
  libatomic1:arm64
  libasound2-dev:arm64
  pkg-config:arm64
)

pkgs="$(
  apt-cache "${APTOPTS[@]}" depends --recurse \
    --no-recommends --no-suggests --no-conflicts --no-breaks --no-replaces --no-enhances \
    "${seeds[@]}" | awk '/^[a-zA-Z0-9]/ && !/^</ {print}' | sort -u
)"
echo "Downloading $(echo "$pkgs" | wc -l) trixie arm64 packages"
(cd "$DEBS" && apt-get "${APTOPTS[@]}" download $pkgs)

for deb in "$DEBS"/*.deb; do
  dpkg-deb -x "$deb" "$SYSROOT"
done

# Debian usr-merge: linker scripts reference /lib/aarch64-linux-gnu/...
ln -sfn usr/lib "$SYSROOT/lib"

echo "Sysroot ready: $SYSROOT"
echo "  export GIGA_EDGE_SYSROOT=\"$SYSROOT\""
echo "  export CFLAGS=\"-L$SYSROOT/usr/lib/aarch64-linux-gnu\""
echo "  export CXXFLAGS=\"-L$SYSROOT/usr/lib/aarch64-linux-gnu\""
echo "  strings $SYSROOT/lib/aarch64-linux-gnu/libc.so.6 | grep '^GLIBC_2.4' | sort -V | tail -3"
