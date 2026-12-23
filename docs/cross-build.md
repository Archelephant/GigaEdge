# Cross-build and promotion topology (D8, updated 2026-12-23)

## Decision

Native compilation on the Raspberry Pi is **abandoned**: compilation froze the Pi and
SSH became unavailable (`Connection refused`, `stdio forwarding failed`,
`Connection closed by UNKNOWN port 65535`) on
`ssh -o ProxyJump=slonik@213.171.26.59 -p2224 archelephant@localhost`.

All builds and pre-deploy tests happen on the cross-build/test stand. The Pi only pulls
and runs verified artifacts. GitHub is the transport/promotion channel between stand and Pi.

## Machines

| Role | Access | Verified facts |
|---|---|---|
| Cross-build / pre-deploy test stand | `ssh -o ProxyJump=slonik@213.171.26.59 -p2222 archelephant@localhost` (key bootstrap: `ssh-copy-id -o ProxyJump=slonik@213.171.26.59 -p2222 archelephant@localhost`) | Ubuntu 24.04 x86_64 (kernel 7.0.0-56-generic), 8 cores, 30 GB RAM (29 GB available), gcc 15.2.0, python3/git/curl/make/rsync present; `cmake`, `aarch64-linux-gnu-*`, `git-lfs`, `qemu-user-static`, `doxygen` not installed yet; non-interactive `sudo` unavailable |
| Raspberry Pi 5 (deploy/smoke only) | `ssh -o ProxyJump=slonik@213.171.26.59 -p2224 archelephant@localhost` | Last verified 2026-12-14: aarch64 Debian 13 trixie, kernel 6.18.65+rpt-rpi-2712, 4 cores, 16 GB RAM, gcc 14.2.0, Python 3.13.5; cmake not installed; no capture device attached; HDMI playback only; target USB mic `0573:1573` not currently connected |

## Promotion flow (GitHub as the link)

1. Stand (2222): checkout this repo with submodule (`git submodule update --init --recursive`), build the `linux_aarch64` cross target with `cmake/presets/voice_assistant.cmake`, run unit/coverage/docs/sanitizer/fuzz/preflight gates, and package `build_<os>/install`, host binary, configs and `models/manifest.yaml` into a release archive.
2. Stand: push source/reports to GitHub; publish the verified archive as a GitHub Release (tag + SHA-256 checksum) only after `scripts/preflight.sh` passes.
3. Pi (2224): download the GitHub Release artifact by tag, verify SHA-256, unpack into a new `/opt/gigaedge/releases/<version>` directory, repoint `/opt/gigaedge/current`, run `tool-policy check` and the smoke test, then `systemctl reload` / `restart`. Never compile or download model weights from the Pi during release.
4. Rollback: repoint `current` to the previous release directory and restart; models and `/etc/gigaedge/tool_policy.yaml` are untouched.

## Stand toolchain prerequisites (to install interactively on stand)

The stand has no non-interactive sudo, so an operator with interactive sudo installs:

```bash
sudo apt-get update
sudo apt-get install -y cmake ninja-build build-essential \
  g++-aarch64-linux-gnu binutils-aarch64-linux-gnu \
  debootstrap qemu-user-static binfmt-support git-lfs \
  python3-pip python3-venv libasound2-dev
python3 -m pip install --user -r requirements.txt
```

Pi OS sysroot: prepare a Debian 13 (trixie) aarch64 sysroot on the stand and pass it in `GIGA_EDGE_SYSROOT`. The SDK toolchain (`third_party/giga-edge-sdk/tools/cmake/linux_aarch64.toolchain.cmake`) reads `GIGA_EDGE_SYSROOT` from the environment. For cross tests, use `qemu-aarch64 -L <sysroot>` via `CMAKE_CROSSCOMPILING_EMULATOR` as documented in the SDK README.

## Cross-build command shape (SDK-documented)

```bash
cd third_party/giga-edge-sdk
GIGA_EDGE_SYSROOT=/path/to/pi-sysroot \
  ./tools/scripts/build_giga_edge.sh --target-os linux_aarch64 \
  --preset <absolute path to cmake/presets/voice_assistant.cmake> \
  --build-type Release --skip-tests
```

Verify architecture:

```bash
file build_linux_aarch64/install/lib/* build_linux_aarch64/giga_edge/<host-target> | grep -i 'aarch64\|ARM aarch64'
```

(Exact preset path and host target name are fixed when the host application CMake integration lands in tasks 2.1/3.1.)

## 16 GB-class testing

The stand has 30 GB RAM (29 GB free), enough to load the ~3.3 GB of weights and run
model/runtime tests with the same 16 GB-class budget before deployment. Note: ARM timing,
thermal behaviour, and USB audio `0573:1573` capture can only be confirmed on the Pi
(tasks 8.5, 9.1, 9.2, 9.4); pre-deploy results from the stand are a gate, not a substitute.
