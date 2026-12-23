# Dependencies register

Status: **pinned against the vendored SDK** (2026-12-16). The SDK source is present as the git submodule `third_party/giga-edge-sdk` at commit `2b6ffad3c4f07be7a1447f267c1e12009698c6eb` ("Giga Edge SDK 1.0.0", 2026-11-27). All pins below come from the SDK's own `tools/scripts/download_dependencies.sh` and build scripts; the real link map still has to be audited after the first build (task 2.7).

## Studied sources (2026-12-16)

- Vendored GigaEdge SDK: `third_party/giga-edge-sdk` (README, `CMakeLists.txt`, `cmake/presets/offline_assistant.cmake`, `tools/scripts/build_giga_edge.sh`, `tools/scripts/download_dependencies.sh`, `tools/scripts/sdk_deps_info.cmake`, `tools/scripts/preset_ci_info.cmake`, `giga_edge/modules/llm/README.md`, `example/offline_assistant/model/meta.json`)
- GigaEdge LLM model card: https://huggingface.co/ai-sage/GigaEdge-LLM
- GigaEdge Enhance model card: https://huggingface.co/ai-sage/GigaEdge-Enhance
- GigaEdge SDK upstream: https://github.com/salute-developers/giga-edge-sdk
- Raspberry Pi documentation: https://www.raspberrypi.com/documentation/computers/raspberry-pi-5.html (page shell only); https://www.raspberrypi.com/documentation/computers/configuration.html was blocked by Cloudflare in this environment. Pi-specific deployment details therefore also rely on direct target inspection (see "Target hardware").

## Target hardware / build topology (updated 2026-12-23)

- **Cross-build + pre-deploy test stand (primary):** `ssh -o ProxyJump=slonik@213.171.26.59 -p2222 archelephant@localhost` (verified 2026-12-23: Ubuntu 26.04.1 x86_64, 8 cores, 30 GB RAM, unprivileged toolchain under `~/.local-cross`: cmake 4.5.1, ninja 1.13.2, gcc 15.2.0 aarch64 cross, git-lfs 3.7.1, huggingface_hub 0.36.0, Debian 13 trixie aarch64 sysroot glibc 2.41). Has enough RAM for 16 GB-class model/runtime tests.
- **Deploy/smoke target Pi (no builds):** `ssh -o ProxyJump=slonik@213.171.26.59 -p2224 archelephant@localhost` (last verified 2026-12-14: Raspberry Pi 5, aarch64, Debian 13 trixie, kernel 6.18.65+rpt-rpi-2712, 4 cores, 16 GB RAM, gcc 14.2.0, Python 3.13.5; cmake not installed; no capture device attached; playback HDMI only). Intended mic: USB `0573:1573` Zoran/Nogatech (not currently connected).
- **Native Pi build: abandoned.** Pi freezes during compilation and SSH becomes unavailable (`Connection refused / stdio forwarding failed` on port 2224). Do not compile on Pi.
- **Promotion path:** cross-build + tests on stand (2222) -> publish verified artifact via GitHub -> Pi (2224) pulls/deploys artifact only.

## Direct project dependencies

| Dependency | Version / pin | Purpose | License | Size impact | Justification | Status |
|---|---|---|---|---|---|---|
| GigaEdge SDK (`salute-developers/giga-edge-sdk`) | commit `2b6ffad3c4f07be7a1447f267c1e12009698c6eb` ("Giga Edge SDK 1.0.0", 2026-11-27), submodule `third_party/giga-edge-sdk` | Runtime/graph, offline assistant modules, model loading, MCP/HA integration | MIT | code + linked libs (measure at build) | Required by design D1; provides graph runtime and offline-assistant components | **Pinned** |
| llama.cpp (SDK-pinned fork) | upstream `ggml-org/llama.cpp` commit `d81235049384534c167caea52b85a694f6103d14` (SDK `tools/scripts/download_dependencies.sh`) + SDK patches `third_party/giga-edge-sdk/tools/dependencies/patches/llama.cpp/` (oss-tree `24671c8ee519082f67051a0450b828a9fc56d96d`) | LLM inference (GigaEdge LLM GGUF + Gemma 4 GGUF) | MIT (upstream) + SDK patches | built static/shared lib (TBD) | Required for `llm`/`function_calling`; stock llama.cpp insufficient per GigaEdge LLM card | **Pinned by SDK submodule; verify SWA/gpt-4o/MTP patch coverage during build** |
| ONNX Runtime | fork `intel/onnxruntime` commit `7a6cef6fe3672c5d59f1925e5f7c0a03dcfbc90e` + SDK patches; override via `GIGA_EDGE_ORT_REPO` | ASR/EOU/TTS/Enhance inference | MIT | built shared/static lib (measure at build) | Required by `ONNXRUNTIME_ENABLED` backend | **Pinned** |
| TensorFlow Lite | TensorFlow commit `72fbba3d20f4616d7312b5e2b7f79daf6e82f2fa` (TF 2.20 tree) + SDK patches | Spotter (wake word) inference | Apache-2.0 | built lib (measure at build) | Required by `TFLITE_ENABLED` backend (`spotter`) | **Pinned** |
| GigaEdge Enhance | `salute-developers/giga-edge-enhance` commit `864b1e81ebed46c71c7a9a7363258b4258585628` (needs Git LFS for `cmake/patches/rnnoise.patch`) | Optional noise suppression (`enhance` module, `quality48` model) | MIT | built with SDK | Required by module `enhance` in D1; model enabled only if CPU budget allows (task 9.1) | **Pinned** |
| yaml-cpp | `jbeder/yaml-cpp` commit `a6bbe0e50ac4074f0b9b44188c28cf00caf1a723` | Configuration parsing (SDK dependency) | MIT | built lib | Used by SDK config loading | **Pinned** |
| Catch2 | `catchorg/Catch2` commit `182c910b4b63ff587a3440e08f84f70497e49a81` | C++ unit tests (SDK uses it; project tests use it too) | BSL-1.0 | test-only | Required by tasks 1.8+; already in SDK dependency set | **Pinned** |
| curl | `curl/curl` commit `01346829096c61b372692f6dc43ffa778c6caccd` | MCP HTTP transport (`web_transport_curl`) | curl license | built static/shared lib | Built by default when `web_transport_curl` is selected; `--no-build-curl` can use system curl instead | **Pinned** |
| OpenSSL | 3.6.0 release archive, sha256 `b6a5f44b7eb69e3fa35dbf15524405b44837a481d43d81daddde3ff21fcbb8e9` | TLS backend for curl | OpenSSL license / Apache-2.0 (3.x) | built with curl | Built together with curl when OpenSSL backend is used | **Pinned** |
| ALSA (libasound) | system package on Pi (exact version recorded at install) | Audio capture/playback (`audio_io`) | LGPL-2.1+ (system) | system | Required for USB mic/speaker I/O | **System dep** |
| Doxygen | 1.9.8 (`1.9.8+ds-2ubuntu0.1`, Ubuntu noble; verified 2026-12-23) | API/contract docs gate (`scripts/check_docs.sh`) | GPLv2 (tool) | tool-only | Required by tasks 1.9/7.8 | **Tooling / verified** |

### SDK-provided / transinitive dependencies

Pinned by `third_party/giga-edge-sdk/tools/scripts/download_dependencies.sh`; they arrive through the SDK presets/backends, not as project-level downloads. Registering them is required for reproducibility and sanitizer triage (D11).

| Dependency | Pin | Purpose |
|---|---|---|
| jsoncpp | `69098a18b9af0c47549d9a271c054d13ca92b006` | SDK core dependency |
| audiofile | `004065d01e9b7338580390d4fdbfbaa46adede4e` | Audio file I/O (`AudioFile`) |
| eigen | `1d8b82b0740839c0de7f1242a3585e3390ff5f33` (gitlab.com/libeigen/eigen) | `features` package and TFLite/ORT build dependency |
| kissfft | `3050076ab30ed15e4cec8ce68d93f6e5bb82dee3` | `features` FFT package |
| dsplib | `df48e6d81b314738be63ccd9963138ce57f25928` | `audio` module package |
| abseil-cpp | `bc257a88f7c1939f24e0379f14a3589e926c950c` | Common deps (protobuf/TFLite/ORT) |
| re2 | `6dcd83d60f7944926bfd308cc13979fc53dd69ca` | Common deps |
| protobuf | commit `f0dc78d7e6e331b8c6bb2d5283e06aa26883ca7c`, oss-tree `2bc0d8e80b319b082b1ad7868079b22bc5c07bff` | Common deps, TFLite/ORT model tooling |
| flatbuffers | `595bf0007ab1929570c7671f091313c8fc20644e` | Common deps, TFLite schema |
| cpuinfo | `de0ce7c7251372892e53ce9bc891750d2c9a4fd8` | Common deps, CPU detection |
| farmhash | `0d859a811870d10f53a594927d0d0b97573ad06d` | TFLite dependency |
| fft2d | `c6fd2dd6d21397baa6653139d31d84540d5449a2` | TFLite dependency |
| gemmlowp | `16e8662c34917be0065110bfcd9cc27d30f52fdf` | TFLite dependency (TF 2.20) |
| ml_dtypes | `00d98cd92ade342fef589c0470379abb27baebe9` | TFLite dependency (TF 2.20) |
| neon2sse | `a15b489e1222b2087007546b4912e21293ea86ff` | TFLite dependency |
| ruy | `3286a34cc8de6149ac6844107dfdffac91531e72` | TFLite dependency (TF 2.20) |
| fp16 | `0a92994d729ff76a58f692d3028ca1b64b145d91` | TFLite headers dependency (TF 2.20) |
| boost cmake | `81b08178c629b94b67e3baff5b1b9bee25db7f3a` | ONNX Runtime dependency (mp11) |
| date | `6e921e1b1d21e84a5c82416ba7ecd98e33a436d0` | ONNX Runtime dependency |
| GSL | `a3534567187d2edc428efd3f13466ff75fe5805c` | ONNX Runtime dependency |
| nlohmann/json | `9cca280a4d0ccf0c08f47a99aa71d1b0e52f8d03` | ONNX Runtime dependency |
| mp11 | `0a0b5fb001ce0233ae3a6f99d849c0649e5a7361` | ONNX Runtime dependency |
| onnx | `e709452ef2bbc1d113faf678c24e6d3467696e83` | ONNX Runtime dependency |
| SafeInt | `4cafc9196c4da9c817992b20f5253ef967685bf8` | ONNX Runtime dependency |

Only-if-enabled dependencies (not downloaded by the current preset): `libarchive` (`86c9361fdb4298993f74064b8a0768d07678421e`) and `zlib` (`51b7f2abdade71cd9bb0e7a373ef2610ec6f9daf`) for `ARCHIVE_SUPPORT` (off); `openfst` 1.8.4 for `fst` (excluded); `ncnn` (`c4193aadbbb56582aa87b1850dd3d98fb8fd936d`) for `NCNN_ENABLED` (off); XNNPACK set (`585e73e63cb35c8a416c83a48ca9ab79f7f7d45e`, pthreadpool `c2ba5c50bb58d1397b693740cf75fad836a0d1bf`, fxdiv `b408327ac2a15ec3e43352421954f5b1967701d1`) only with `--tflite-xnnpack`.

## Python (download-time only, no runtime import)

| Dependency | Version | Purpose | License | Justification |
|---|---|---|---|---|
| `huggingface_hub` | `0.36.0` (pinned in `requirements.txt`) | Model download script only (`scripts/fetch_models.sh`) | Apache-2.0 | Minimal, pinned; no runtime component imports Python (D1/D3) |

## SDK module set (preset source of truth)

From `cmake/presets/voice_assistant.cmake` (matches design D1 and uses the SDK preset format):

`assistant_core, audio, audio_io, common, enhance, events, features, function_calling, llm, mcp, mcp_http, model, personalization, smart_home_ha, spotter, synthesis_text, tts, web, web_transport_curl`

Backend options (SDK names): `TFLITE_ENABLED=ON`, `ONNXRUNTIME_ENABLED=ON`, `USE_VITS_BACKEND=ON`, `LLAMA_CPP_ENABLED=ON`, `NCNN_ENABLED=OFF`, `ARCHIVE_SUPPORT=OFF`.

Explicitly excluded: `fst`, `ncnn`, the virtual-house web UI.

## Models / artifacts (see `models/manifest.yaml`)

| Role | ID / source (pinned revision) | Exact bytes | Last update (source) | License | Notes |
|---|---|---:|---|---|---|
| Wake word «Гига Ёж» | `ai-sage/GigaEdge-Models` `spotter` @ `d73a095e41605a0c943b3058d37b63e62c77fb5f` | 11,345,965 | 2026-11-26 | MIT | 3 files (TFLite + config + meta) |
| EOU | `ai-sage/GigaEdge-Models` `eou` @ `d73a095` | 2,114,281 | 2026-11-26 | MIT | 3 files (ONNX + config + meta) |
| ASR GigaAM v4 e2e RNN-T int8 encoder | `ai-sage/GigaEdge-Models` `asr` @ `d73a095` | 248,642,538 | 2026-11-27 | MIT | 6 files (ONNX + weights + config + vocab + meta + license) |
| TTS VITS (2 RU voices) | `ai-sage/GigaEdge-Models` `tts` @ `d73a095` | 279,619,081 | 2026-11-26 | MIT + component notices | 53 files (ONNX + data + RU text dictionaries + licenses) |
| Home LLM function_calling Q4_0 | `ai-sage/GigaEdge-LLM` `function_calling` @ `90f4c04fa7611ecec7f8c9294d2055cf5070befc` | 90,581,851 | 2026-11-27 | MIT | GGUF `full-Q4_0` + config + meta; requires SDK-patched llama.cpp |
| Chat LLM | `google/gemma-4-E2B-it` `gemma-4-E2B-it-QAT-Q4_0.gguf` @ `4adf15748de9e1a0097b6274cee9c15836c41c37` | ~2,813,203,579 (unverified) | 2026-11-03 | Apache-2.0 / Gemma terms | Gated repo: exact filename/bytes pending authenticated download |
| Denoise (optional) | `ai-sage/GigaEdge-Enhance` `quality48/onnx` @ `f1553bd1859bcef52d0037a0ebe4d17da293548e` | 9,068,688 | 2026-11-25 | MIT | 2 files; optional, resamples 16kHz->48kHz->16kHz |

All revisions are pinned to Hugging Face commit SHAs in `models/manifest.yaml` (2026-12-23). Byte counts for the six ungated roles are from the pinned HF tree API and are verified against a clean download (task 1.6). Chat LLM remains gated pending operator HF token/terms acceptance.

## Known constraints extracted from studied docs

- GigaEdge LLM GGUF requires the SDK's patched llama.cpp (per-layer Qwen3 SWA, pruned gpt-4o pre-tokenizer, fused MTP speculative decoding). Stock llama.cpp is not sufficient.
- GigaEdge LLM `function_calling/` is an SDK model part (`meta.json`/graph/config layout) meant to be loaded by `giga-edge-sdk` offline assistant graph.
- SDK offline assistant demo graph shape matches required pipeline: hotword/spotter -> EOU/ASR -> LLM tool calls -> TTS; models are split into submodels (`spotter`, `asr`, `eou`, `function_calling`, `tts`, etc.).
- SDK build: `./tools/scripts/build_giga_edge.sh --target-os <os> --preset <path-to-preset>` then build the example; supports `linux_aarch64` cross-build with `tools/cmake/linux_aarch64.toolchain.cmake` and `GIGA_EDGE_SYSROOT`; macOS/Linux/Windows build deps listed in SDK README.
- `tools/scripts/sdk_deps_info.cmake` derives the dependency list from the preset's modules and options, so `cmake/presets/voice_assistant.cmake` must use SDK variable names (`TFLITE_ENABLED`, `ONNXRUNTIME_ENABLED`, `USE_VITS_BACKEND`, `LLAMA_CPP_ENABLED`, `NCNN_ENABLED`).
- Raspberry Pi 5 target is aarch64 Debian 13 (glibc 2.41) in our environment; native build is abandoned (Pi freezes during compilation, design D8). The cross toolchain builds against an unprivileged Debian 13 trixie aarch64 sysroot (`~/.local-cross/trixie-sysroot`).

## Link-map audit status

No real link map is available yet because the SDK has not been built in this workspace. `scripts/check_link_map.py` (to be added with build wiring) must fail on any linked library not registered in this file once a build is produced (task 2.7).
