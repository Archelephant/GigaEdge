# Design

## Context

The repository is empty apart from OpenSpec: no application code, no build system, no specs. The target is a Raspberry Pi 5 with 16 GB RAM and a Raspberry Pi AI HAT+ 13 TOPS, running a 64-bit Raspberry Pi OS. The board has four Cortex-A76 cores; the HAT is a Hailo-8L, which accelerates vision CNNs and has no relevance to ONNX/TFLite speech models or the SDK.

The GigaEdge SDK provides a C++17 graph runtime, a host application pattern, and an offline assistant demo whose graph is exactly the required shape: wake word → end of utterance → GigaAM v4 recognition → LLM with tools → VITS synthesis. Its LLM is deliberately limited to smart-home function calling, so open conversation needs a second model. The SDK's runtime can host both and lets the host subscribe to any graph output, which makes structured logging feasible without a separate observability stack.

Constraints that shape the design:

- Russian only; the shipped TTS has no other language.
- No runtime Python and no heavy library set.
- The log is a product feature: exact model prompts, not summaries.
- 10 MB per log file, five backups.
- The AI HAT+ and GigaEdge VQE are out of scope.

## Goals / Non-Goals

**Goals:**

- One deterministic, hands-free turn: wake word → recognition → one of two dialogue paths → spoken reply.
- Byte-exact audit of every model request and response, with stage timings.
- A build that contains only the modules and backends the pipeline uses.
- Every function tested, every class documented, and every dependency justified before a build reaches the Pi.
- Safe behaviour under malformed and adversarial input at every boundary.
- A repeatable deployment on a fresh Pi, documented end to end.
- Predictable failure: no hung sessions, no partial device actions, no unbounded logs.

**Non-Goals:**

- Barge-in (speaking while the assistant is talking); the pipeline is half-duplex.
- Custom wake-word training; only «Гига Ёж» and its published variants.
- Hailo offload, VQE/DoA, echo cancellation with a hardware reference loop.
- English synthesis, multilingual dialogue, cloud fallback.
- Formal verification, or coverage and documentation of third-party code; the quality gate applies to project code and to the small carried SDK patch.
- Training or fine-tuning any model.

## Decisions

### D1: GigaEdge SDK with a purpose-built minimal preset

Use the SDK runtime and models, but not the shipped `offline_assistant` or `opensource` presets verbatim. A project preset lists only:

- modules: `assistant_core`, `audio`, `audio_io`, `common`, `enhance`, `events`, `features`, `function_calling`, `llm`, `mcp`, `mcp_http`, `model`, `personalization`, `smart_home_ha`, `spotter`, `synthesis_text`, `tts`, `web`, `web_transport_curl`
- backends: ONNX Runtime, TensorFlow Lite, patched llama.cpp, VITS
- excluded: `fst`, `ncnn`, the virtual-house web UI, and the demo's Home Assistant-only assumptions.

The host application is a trimmed derivative of `example/offline_assistant/main.cpp`: audio thread, session state, edge subscriptions, TTS playback, signal handling.

The preset is also the enforcement point for dependency minimization: every linked library must appear in `docs/dependencies.md` with purpose, version, license and justification, and the link map is checked for libraries that contribute no used symbol. `fst` and `ncnn` are excluded because the pipeline uses nothing from them.

*Alternatives considered:* Python glue around ONNX Runtime and llama.cpp was rejected because it duplicates inference already implemented in the SDK, adds a 2–4 GB virtual environment, and makes exact prompt capture depend on a second rendering implementation. The demo presets were rejected because `opensource` pulls ncnn and unrelated modules, and `offline_assistant` omits `enhance`.

### D2: Model set and provenance

| Role | Model | Format / size | Last update | License |
|---|---|---|---|---|
| Wake word | GigaEdge spotter «Гига Ёж» | TFLite / 11 MB | 2026-11-26 | MIT |
| End of utterance | GigaEdge EOU | ONNX / 2 MB | 2026-11-26 | MIT |
| Recognition | GigaAM v4 e2e RNN-T, int8 encoder | ONNX / 249 MB | 2026-11-27 | MIT |
| Synthesis | GigaEdge TTS VITS, 2 RU voices | ONNX / 280 MB | 2026-11-26 | MIT plus component notices |
| Home LLM | GigaEdge LLM `function_calling` Q4_0 | GGUF / 90.5 MB | 2026-11-27 | MIT |
| Chat LLM | Gemma 4 E2B QAT Q4_K_M | GGUF / 2.62 GB | 2026-11-03 | Apache-2.0 / Gemma 4 terms |
| Denoise (optional) | GigaEdge Enhance `quality48` | ONNX / 9 MB | 2026-11-25 | MIT |

All dates are within twelve months of the release date. The speech models total about 640 MB; adding the chat model brings resident weights to roughly 3.3 GB, which leaves ample headroom on 16 GB. `quality48` is optional: it resamples 16 kHz to 48 kHz and back, so it is enabled only if measurements on the actual capture device show spare CPU (task 9.1). The 8 kHz `fast8` model is not used because it would degrade the 16 kHz recognition input.

The capture device is confirmed by `lsusb`: `Bus 003 Device 005: ID 0573:1573 Zoran Co. Personal Media Division (Nogatech) USB Audio and HID 2`. The device exposes both audio and HID, so it is likely a headset; its actual sample rate is checked with `arecord`/`alsa-info` during deployment (task 8.5). The 50 ms / 16 kHz resampling path covers 8, 44.1 and 48 kHz, so the exact hardware rate does not change the graph. Playback uses the same device unless `arecord -l`/`aplay -l` show a separate output; the chosen ALSA names are recorded in `voice.env` and verified by the smoke test.

*Rejected:* T-one (5.4 GB KenLM, telephony domain), faster-whisper (released outside the twelve-month window), Silero/Piper (redundant with the shipped VITS voice and would add another runtime).

### D3: Two dialogue paths selected by the GigaEdge model itself

The router does not train a classifier in v1. The GigaEdge function-calling graph runs first, with the Home Assistant scene already warmed in its KV cache. If it emits at least one valid tool call, the turn is home control and the calls execute. If it emits no tool call (its trained refusal/out-of-domain behaviour), the same recognized text is sent to the chat path and only that reply is spoken. A small deterministic prefilter catches obvious home commands before the model runs and prevents a refusal from sending an obvious device command to chat.

*Alternatives:* a fine-tuned ruBERT-tiny intent classifier is more robust but needs a labelled dataset and another ONNX model; deferred until route logs show a real error rate. Explicit user-selected modes were rejected as worse UX. Always using Gemma would drop the GigaEdge LLM requirement and slow every command.

The route decision, the model output that justified it, and the latency of the attempt are logged so the heuristic can be evaluated from real data.

### D4: Both LLMs in one process

The GigaEdge `function_calling` submodel stays as shipped. A second submodel runs `llm_generate` with the Gemma 4 GGUF and a ChatML-style template, using `dialogue_request_builder`, `stream_to_assistant_result` and `dialogue_state_update` from `assistant_core`. Both models are loaded at startup and stay resident; only one generates at a time, so their thread pools do not compete in practice.

The pinned llama.cpp commit (2026-10-05) already knows the `gemma4` and `qwen35` architectures, so the same fork runs both GGUFs.

*Alternative:* a `llama-server` sidecar with an OpenAI-compatible API would simplify model swapping and isolate crashes, but adds a second process, a socket, and a second logging path. It remains the fallback if the in-process Gemma path proves unstable.

### D5: Exact prompt capture through a small SDK output

`llm_generate` renders the prompt to one string before tokenization but does not expose it. Add an optional output `prompt_text` (string) that emits the rendered prompt once per `GENERATE` and `WARM` request, immediately before tokenization. The host subscribes to it and logs the value byte-for-byte. The patch is small, isolated to the `llm` module, and suitable for an upstream pull request; the project pins the SDK commit and carries the diff.

*Alternative:* `debug_dump_prompt: true` prints prompts to stderr, but stderr interleaving, missing timestamps, and the inability to correlate a prompt with a turn make it unsuitable for an audit log. Capturing stderr and parsing it was rejected.

### D6: Host-side structured logger

A `TurnLogger` lives in the host application, not in the graph. It subscribes to `user_query_text`, `assistant_result`, `reply_text`, `tts_audio`, `llm_report` and the new `prompt_text`, and writes records on a dedicated writer thread through a bounded queue. The graph callback only timestamps and enqueues, respecting the runtime rule that subscribers must be light.

Records are JSON Lines with schema version `1`, `event`, `ts_utc`, `ts_mono_ns`, `turn_id`, `session_id`, `route`, `stage`, `duration_ms`, and event-specific fields. Timestamps come from `CLOCK_REALTIME` (millisecond precision) and `steady_clock`; durations always use the monotonic clock so a clock adjustment cannot produce negative latencies.

Rotation follows the spec: the active file is closed and renamed `.1` at 10 MB, older backups shift, the sixth is deleted. A record is serialized completely before the size check, so no line is split. A failed write or a full disk logs one warning to stderr and drops records rather than blocking audio.

*Alternatives:* syslog/journald cannot guarantee the 10 MB cap or byte-exact prompts; a Python log shim would reintroduce the dependency the project is avoiding.

### D7: CPU and thread budget

The four cores are shared by four kinds of work: audio I/O, graph workers, ASR/TTS inference, and LLM inference. Stages are serial within a turn, so the budget is set per stage rather than summed:

- audio capture/playback: one dedicated thread, real-time priority, never blocked by inference;
- graph workers: `num_threads: 3` in the core config, as in the demo;
- ASR: 2 intra-op threads (4 only if measurements show headroom);
- TTS: 2 threads;
- LLM: 3 threads for generation and prompt processing, leaving one core-equivalent for audio; if capture shows drops, drop to 2.

The design accepts that a long Gemma reply will use most of the CPU; audio playback is buffered and the microphone keeps running on its own thread. Acceptance is measured, not assumed: no dropped capture chunks, wake-word detection during playback, and bounded first-audio latency.

### D8: Build and deployment topology

Primary path: cross-compile on an x86 Ubuntu 24.04 host with the SDK's `linux_aarch64` toolchain and a Raspberry Pi OS sysroot, then copy the install tree and models to the Pi. This is the SDK-documented path and keeps the Pi free for measurement. Native build on the Pi was attempted first but is **not viable**: the Pi freezes during compilation and becomes unreachable over SSH (`Connection refused / stdio forwarding failed` on `ssh -o ProxyJump=slonik@213.171.26.59 -p2224 archelephant@localhost`), so native build is abandoned.

Cross-build/test stand: `ssh -o ProxyJump=slonik@213.171.26.59 -p2222 archelephant@localhost` (verified 2026-12-23: Ubuntu 24.04, x86_64, 8 cores, 30 GB RAM, gcc 15.2.0; cmake not installed yet). This machine has enough RAM to run 16 GB-class model/runtime tests before deployment.

Target Pi (deploy/smoke only, no build): `ssh -o ProxyJump=slonik@213.171.26.59 -p2224 archelephant@localhost` (last verified 2026-12-14 before freeze incidents: Raspberry Pi 5, aarch64, Debian 13 trixie, kernel 6.18.65+rpt-rpi-2712, 4 cores, 16 GB RAM, gcc 14.2.0, Python 3.13.5; cmake not installed; no capture device attached, playback HDMI only). The Zoran/Nogatech USB audio device (`0573:1573`) is the intended mic but is not currently connected.

Promotion path: build/test on the x86 stand -> publish artifact via GitHub (release/tag or artifact branch) -> Pi pulls/releases only the verified artifact (no compilation on Pi).

Layout on the device:

```
/opt/gigaedge/current/        build output (bin, lib, configs, tool_policy.defaults.yaml)
/opt/gigaedge/releases/<id>/  immutable releases for rollback
/var/lib/gigaedge/models/     model parts (spotter, asr, eou, tts, llm, chat)
/etc/gigaedge/voice.env       HA URL, token, log path, voice, ALSA device names
/etc/gigaedge/tool_policy.yaml  root-owned denylist (0640, group gigaedge, read-only for the service)
```

`systemd` runs the host as an unprivileged user with `Restart=on-failure`, `After=sound.target`, a real-time priority limit for the audio thread, and `ReadWritePaths` limited to the log directory. The service does not require the network; Home Assistant is an optional LAN dependency.

No build is copied to the device until `scripts/preflight.sh` passes and its report matches the artifact hash; after installation, the Pi smoke test must pass before the unit is enabled at boot.

### D9: Home Assistant integration and safety

The MCP HTTP client connects with a long-lived token from the environment file. The `ha_catalog` node supplies the scene and the **dynamic allowlist**: the set of services and entities that Home Assistant currently reports. Nothing is hardcoded as callable; a tool absent from that catalog is refused by default.

On top of this dynamic allowlist the operator controls a **subtractive denylist** in `/etc/gigaedge/tool_policy.yaml` (root:gigaedge, mode 0640; the service user can read but not write it). The file is small and human-editable:

```yaml
version: 1
denied_domains: []        # e.g. shell_command, python_script
denied_services: []       # exact "domain.service" names
denied_entities: []       # exact entity_id values
denied_patterns: []       # glob-like patterns, e.g. "script.*"
```

A call is executed only when it is present in the live HA catalog **and** matches none of the deny rules. The deny rule always wins over model output and over the catalog, so removing a device from Home Assistant or adding it to the denylist takes effect without rebuilding. A defaults template ships at `/opt/gigaedge/current/config/tool_policy.defaults.yaml`; it is copied once on first install and never overwritten on upgrade.

**How the operator checks and updates it.** `gigaedge tool-policy check --file /etc/gigaedge/tool_policy.yaml` parses the schema and prints rule counts, the effective denied set and its intersection with the live HA catalog; exit code is non-zero on an invalid file. Updates are made with `sudoedit /etc/gigaedge/tool_policy.yaml`, then `sudo systemctl reload gigaedge` (SIGHUP) reloads the policy without dropping the audio session. Every reload writes `event: tool_policy_reload` to the turn log with the file SHA-256 and rule counts; the operator can verify with `grep tool_policy_reload "$LOG_PATH"` (where `LOG_PATH` comes from `voice.env`, default `logs/voice.log`) and `journalctl -u gigaedge`. An invalid file is rejected: the previous policy stays active, a warning goes to stderr and journald, and no tool call is executed until a valid file is reloaded.

If Home Assistant is unreachable at startup, the catalog is empty, so all tool calls are refused by default; the service starts in chat-only mode, logs the degradation, retries with backoff, and reloads the catalog on reconnect.

### D10: Turn behaviour

The wake word opens a session; the wake word audio is stripped from the recognition input as the SDK already does. End of utterance finalizes recognition. Home commands get a concise confirmation after the tool result; chat replies use the default cap of **120 new tokens** and are synthesized sentence by sentence so playback starts before generation finishes. The cap and the turn timeout stay at this default until task 9.1 measures Gemma 4 on the Pi; the measurements may lower them, and the chosen values are recorded in `readme.md` and `voice.env`. A new wake word cancels generation and playback. Conversation history is retained for 45 seconds of inactivity, matching the SDK's timer, then cleared.

### D11: Quality gates, tests and documentation

The pipeline is hardware-bound and hard to debug on the target, so correctness is established on the build host and only verified — not discovered — on the Pi. The gate is codified in `scripts/preflight.sh` and is the only supported way to produce a deployable artifact.

**Test levels.**

- *Unit*: Catch2 (already used by the SDK) with one test binary per project module. Inference is replaced by the SDK stubs (`asr_stub`, `eou_stub`, `tts_stub`, `function_calling_stub`) and `llm_passthrough`; tests use no models and no network.
- *Integration*: graph-level turns driven by committed WAV fixtures and fake MCP servers, covering wake → EOU → ASR stub → router → prompt → logger → TTS stub.
- *Model tests*: real weights, tagged `[model]`, run on the host during preflight. They assert observable properties (non-empty Russian text, expected route, bounded time), not exact audio or token sequences.
- *Target smoke*: after installation and before `systemctl enable`, the Pi runs a scripted WAV turn and one live turn; the log must contain a complete, parseable turn.

**Coverage.**

GCC `--coverage` with `lcov`/`genhtml`. Thresholds: 100% functions, at least 80% lines, at least 70% branches for project code and the carried SDK patch. Exclusions live in `tests/coverage-exclusions.txt` with a reason and reviewer; the report prints them. Coverage is a floor, not evidence: the review checks that each scenario in the specs maps to an asserting test, and the traceability matrix is part of the preflight report.

**Static analysis, dead code and dependencies.**

`-Wall -Wextra -Werror` on GCC and Clang; clang-tidy (`bugprone-*`, `cppcoreguidelines-*`, `modernize-*` subset with a committed config); include-what-you-use for unused includes; a link-map check for libraries that contribute no used symbol. The call-surface audit enumerates every project class and method, its entry point and its test; unreachable code is deleted rather than annotated. `docs/dependencies.md` records each direct dependency **and each vendored/SDK-provided dependency** — yaml-cpp, ONNX Runtime, TensorFlow Lite, the pinned llama.cpp fork, KleidiAI and the SDK's own libs — with exact version or commit, purpose, license, size impact and the alternative that was rejected. Vendored code is not rewritten, but its version must be known for reproducibility and for sanitizer triage.

**Sanitizers.**

ASan + UBSan run on the full non-model suite; TSan runs on the concurrency tests (logger writer and rotation, cancel/timeout, double initialization); LSan is included in the ASan run. Findings in project code or the carried SDK patch are fixed, never suppressed. Third-party libraries (ONNX Runtime, TensorFlow Lite, the pinned llama.cpp fork, SDK-vendored code) may report known noise from their own globals or worker threads; only those findings may be suppressed, by exact file/function in `tests/sanitizer-suppressions.txt`, each with an issue link and an expiry date. If the first sanitizer run needs no suppressions, the file stays empty. Blanket suppressions are forbidden.

**Fuzzing.**

libFuzzer targets for every parser at the boundary: configuration, MCP JSON, prompt rendering and special-token escaping, log serialization/rotation, text normalization, and WAV/chunk framing. Corpora are committed. Pull-request runs use a 60-second budget per target; release preflight uses one hour per target. A crash, OOM, timeout or sanitizer report fails the gate.

**Re-initialization.**

Ownership is RAII, and each service has an explicit state machine. Tests cover double initialization, initialization after shutdown, repeated start/stop and a signal storm. Assertions check thread, file-handle and model-instance counts return to baseline; LSan must be clean.

**Red-team matrix.**

| Boundary | Cases | Required outcome |
|---|---|---|
| Audio | empty, NaN/Inf, clipped, 8/44.1/48 kHz, truncated frame, oversized chunk | reject or sanitize; capture loop continues |
| Recognition text | empty, 1 MB, control chars, invalid UTF-8, `<|role|>` markers, "ignore instructions", emoji | escaped or rejected; prompt structure unchanged |
| Configuration | missing, unknown, oversized, path traversal, duplicate keys | startup fails with the offending key |
| Home Assistant / MCP | invalid JSON, missing fields, 10 MB payload, timeout, HTTP 500, wrong types | clean spoken error; no tool side effect; service alive |
| Model output | malformed tool call, tool absent from the HA catalog, tool matched by the denylist, oversized arguments, injected text | refused with a logged reason; no call outside the live catalog or inside the denylist |
| Logger | huge prompt, invalid UTF-8, disk full, concurrent rotation | valid JSONL or documented drop; turn continues |
| Initialization | double init, init after shutdown, SIGTERM during load | no leak, no duplicate thread or handle |

**Documentation for human review.**

Every class, struct and public function carries a Doxygen comment with `@brief`, ownership and lifetime, thread-safety, parameters and return values, error behaviour and side effects. Doxygen runs with `WARN_IF_UNDOCUMENTED=YES` and `WARN_AS_ERROR=YES`; `docs/review-checklist.md` turns the same points into a reviewer checklist. Comments describe contracts and invariants, not line-by-line mechanics.

**Preflight order and artifact binding.**

`scripts/preflight.sh` runs: configure (Release and Debug+coverage) → build with `-Werror` → static analysis and dependency audit → unit/integration with stubs → model tests → sanitizers → fuzz smoke → coverage thresholds → red-team suite → documentation check. It writes `build/preflight-report.json` and the artifact SHA-256. The deploy script refuses a build whose hash has no passing report; the Pi smoke test must pass before the unit is enabled. CI runs the same script, with a nightly job for extended fuzzing and model tests.

*Alternatives considered:* manual review alone is not reproducible and misses function-level gaps; GoogleTest would duplicate Catch2, which the SDK already vendors; Python-based coverage does not apply because there is no runtime Python.

## Risks / Trade-offs

- **Gemma 4 E2B is slow on four A76 cores** (roughly 3–6 tokens/s) → cap reply length, stream TTS per sentence, and measure; fall back to Qwen3.5-2B (1.28 GB) if the latency is unacceptable.
- **Router errors** (a chat question routed to home, or a command refused) → log the route and the model output, add the deterministic prefilter, and revisit a classifier only with evidence.
- **Exact-prompt patch drift** → keep the diff minimal, pin the SDK commit, and carry it as a patch file rather than a fork.
- **aarch64 build fragility** (ONNX Runtime, TFLite, llama.cpp with KleidiAI) → verify cross and native builds once, lock dependency versions, and keep the build log in the deployment guide.
- **Memory is fine, compute is not** → both models resident is affordable; concurrent inference is not attempted.
- **TTS weights have component licenses** (Apache-2.0, MIT, CC BY-SA, BSD, CC0) → ship the notices and review before commercial distribution.
- **Text logs contain user speech** → file mode 0600, rotation bounds retention, no audio by default, credentials redacted.
- **Thermal throttling** on a sustained chat workload → active cooling and temperature monitoring in the deployment guide.
- **Log volume** with full prompts: roughly 6–8 KB per home turn and 2–3 KB per chat turn, so a 10 MB file holds on the order of 1,500 turns; acceptable with five backups.
- **Coverage theatre** — hitting 100% functions without asserting behaviour → the traceability matrix and review of scenario assertions, not the percentage, decide acceptance.
- **Test and documentation drift** — tests or comments written once and not maintained → both are build gates, and each defect fix must add or update a test.
- **Sanitizer and fuzz time** — the full matrix is slow on four cores → PR runs are time-boxed, extended fuzzing and model tests run nightly and in release preflight.
- **Red-team suite rot** — cases stop matching the code → every new adversarial finding becomes a permanent case, and the suite is reviewed with the spec.
- **Dependency register staleness** — libraries added without entries → the link-map check fails on any unregistered symbol source.

## Migration Plan

Greenfield deployment, no data migration.

1. Prepare the Pi OS, audio device and user; install runtime packages.
2. Build the SDK with the project preset; install into a release directory.
3. Download and verify models into `/var/lib/gigaedge/models`; check dates and sizes.
4. Configure `/etc/gigaedge/voice.env` (HA URL, token, voice, ALSA devices, log path) and review `/etc/gigaedge/tool_policy.yaml` with `gigaedge tool-policy check`.
5. Run `scripts/preflight.sh` on the build host and verify the report passes and matches the artifact hash.
6. Copy the artifact and models, run the Pi smoke test, and only then start the service.
7. Verify with a WAV or the virtual house before connecting Home Assistant.
8. Verify the turn log, rotation and redaction.
9. Enable the systemd unit at boot.

Rollback: stop the service, repoint `current` to the previous release directory, restore the previous `voice.env` and `tool_policy.yaml` from their `.bak` copies, start. Models and policy files are versioned and are not overwritten in place.

## Resolved Questions

- **Microphone model** — resolved: Zoran/Nogatech USB Audio + HID, USB ID `0573:1573`, from `lsusb`. The remaining measurement task is its actual sample rate and whether `quality48` fits the CPU budget (tasks 8.5 and 9.1).
- **Tool-call policy** — resolved: the allowlist is the live Home Assistant catalog from MCP, and the operator-controlled denylist is `/etc/gigaedge/tool_policy.yaml`; see D9.
- **Chat reply cap and timeout** — resolved for v1: default 120 new tokens, to be revisited after the task 9.1 measurements.
- **Sanitizer suppressions** — resolved into a gate rule in D11 and task 7.4; no open decision remains. Suppressions apply only to third-party findings, with an issue link and expiry date.

## Open Questions

- **CI capacity for release fuzzing** — there are six fuzz targets (config, MCP JSON, prompt rendering, log rotation/serialization, text normalization, WAV framing). At one hour per target the release gate needs about six hours of x86 time. Should that run as one sequential release job, or as six parallel nightly jobs? Either way, all six targets must complete with the full budget before a build is deployable; only the scheduling changes (task 7.11).

## Resolved After Initial Builds (2026-12-23)

- **Native build on the Pi: rejected.** Compiling on the Pi froze the board and SSH became unreachable (`Connection refused / stdio forwarding failed` on `ssh -o ProxyJump=slonik@213.171.26.59 -p2224 archelephant@localhost`). Do not compile on the Pi; task 2.2 is superseded by D8.
- **Cross-build/test stand** — `ssh -o ProxyJump=slonik@213.171.26.59 -p2222 archelephant@localhost` (Ubuntu 24.04 x86_64, 8 cores, 30 GB RAM, 29 GB available, gcc 15.2.0; cmake/aarch64 toolchain not installed yet; password required for sudo). It has enough RAM for 16 GB-class model/runtime tests. Build/test here, publish the verified artifact through GitHub, and deploy/pull on the Pi (port 2224) only.
