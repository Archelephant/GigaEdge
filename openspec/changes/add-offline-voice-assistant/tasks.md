# Tasks

## 1. Project skeleton, dependencies and test scaffolding

- [x] 1.1 Create the project tree (`app/`, `tests/`, `cmake/presets/`, `config/` including `tool_policy.defaults.yaml`, `deploy/`, `docs/`, `scripts/`, `models/manifest.yaml`) and verify every planned path exists in a tree listing
- [x] 1.2 Write `cmake/presets/voice_assistant.cmake` with only the modules and backends listed in design D1, and verify the configured build graph contains neither `fst` nor `ncnn` (verified via `tools/scripts/preset_ci_info.cmake` and `sdk_deps_info.cmake`)
- [x] 1.3 Add `requirements.txt` containing only `huggingface_hub`, and verify no runtime component imports Python
- [ ] 1.4 Write `docs/dependencies.md` registering every direct dependency, SDK module, vendored dependency (yaml-cpp, ONNX Runtime, TensorFlow Lite, pinned llama.cpp fork, KleidiAI) and inference backend with exact version or commit, purpose, license, size impact and justification, and verify the link map contains no unregistered library (register started; link-map verification blocked until real SDK build/link exists)
- [x] 1.5 Write `scripts/fetch_models.sh` with model identifiers, revisions and target subdirectories, and verify a clean download reproduces the documented sizes (verified 2026-12-23: clean download of 6 ungated roles into `/tmp/opencode/models-clean` — spotter 11,345,965; eou 2,114,281; asr 248,642,538; tts 279,619,081; llm_home 90,581,851; enhance 9,068,688 bytes; `check_manifest.py --models-root ... --roles ...` OK; `llm_chat` download blocked by gated HF repo, pending operator token)
- [x] 1.6 Write `models/manifest.yaml` with role, identifier, size, last-update date and license, and verify the manifest matches the downloaded bytes (all 7 roles pinned to HF commit SHAs, all last_updated within 12 months; exact byte match verified for 6 ungated roles; `llm_chat` size still an estimate pending authenticated download)
- [x] 1.7 Add the manifest check that rejects a model older than twelve months or with an unexpected size, and verify it fails on a doctored entry
- [x] 1.8 Set up Catch2 and CTest with Debug, Release and coverage configurations, and verify a deliberately failing test fails the suite and a passing test succeeds
- [x] 1.9 Add the Doxygen documentation standard (`WARN_IF_UNDOCUMENTED`, `WARN_AS_ERROR`, `WARN_NO_PARAMDOC`) in `scripts/check_docs.sh` and `docs/review-checklist.md`, and verify an undocumented sample class fails the check (verified 2026-12-23 with Doxygen 1.9.8: gate passes on documented scaffold, fails with `Compound gigaedge::UndocumentedSample is not documented` on injected sample)
- [x] 1.10 Add `tests/coverage-exclusions.txt` and the coverage report wiring, and verify the report prints exclusions and enforces 100% functions, 80% lines and 70% branches on a sample module

## 2. SDK build and startup validation

- [ ] 2.1 Cross-build the SDK on the x86 stand (`ssh -o ProxyJump=slonik@213.171.26.59 -p2222 archelephant@localhost`) with the `linux_aarch64` toolchain and a Pi OS sysroot, and verify `file` reports AArch64 for the host binary and shared libraries
- [ ] 2.2 (superseded by D8 update) Native Pi build abandoned: Pi freezes during compilation and SSH becomes unavailable (`Connection refused / stdio forwarding failed` on port 2224). Do not use Pi for builds; use cross-build instead.
- [ ] 2.3 Implement startup validation of model files, audio devices and configuration, and verify a missing or unreadable model aborts with a message naming the file and expected location
- [ ] 2.4 Verify the service refuses to start when the manifest and the files on disk disagree
- [ ] 2.5 Unit-test configuration and denylist parsing for valid input, missing keys, unknown keys, oversized values, duplicate keys, invalid glob patterns, path traversal and wrong file permissions, and verify each case follows the specified accept/reject behaviour
- [ ] 2.6 Add contract comments to the configuration and startup classes, and verify the documentation gate passes
- [ ] 2.7 Run the dependency audit against the real link line, and verify every linked library has a register entry and a used symbol

## 3. Host application and audio pipeline

- [ ] 3.1 Implement the trimmed host application with signal handling and config loading, unit-test its argument and config handling, and document its classes
- [ ] 3.2 Implement 16 kHz mono capture in 50 ms chunks with resampling for other device rates, and verify tests cover 8, 16, 44.1 and 48 kHz plus chunk boundaries
- [ ] 3.3 Add negative audio tests (empty buffer, NaN, infinity, truncated frame, oversized chunk), and verify the capture loop rejects or sanitizes and continues
- [ ] 3.4 Wire the spotter, session state machine and EOU, and verify WAV tests for wake plus command, repeated wake, wake-only and no-speech cases
- [ ] 3.5 Wire GigaAM v4 recognition, and verify a clear Russian WAV yields non-empty text, a noise-only WAV returns to idle, and an empty result never calls a model
- [ ] 3.6 Wire TTS playback with persona voice, and verify completion, cancellation on a new wake word, and empty, huge and control-character text
- [ ] 3.7 Implement the follow-up window after a clarifying question, and verify the next utterance is accepted without the wake word
- [ ] 3.8 Run a 10-minute capture loop under synthetic inference load, and verify no dropped chunks
- [ ] 3.9 Add contract comments to the audio, session and playback classes, and verify the documentation gate passes

## 4. Exact prompt capture

- [ ] 4.1 Add the optional `prompt_text` output to `llm_generate` as a carried patch, and verify the emitted value equals the string passed to tokenization in a module test
- [ ] 4.2 Apply the patch in the pinned build, and verify `GENERATE` and `WARM` requests both emit the prompt after a clean rebuild
- [ ] 4.3 Add escaping and injection tests with role markers, special tokens, control characters, invalid UTF-8 and a 1 MB string, and verify the rendered prompt keeps its structure
- [ ] 4.4 Document the patch and its helper functions, and verify the documentation gate and the patch reproduction instructions both pass

## 5. Dialogue routing and Home Assistant

- [ ] 5.1 Configure the GigaEdge `function_calling` submodel with the Home Assistant MCP connection, and verify a virtual-house command changes the device
- [ ] 5.2 Add the Gemma 4 chat submodel with the ChatML template and dialogue history, and verify a two-turn follow-up keeps context and a reset clears it
- [ ] 5.3 Implement the router (deterministic home prefilter, GigaEdge attempt, fallback to chat), and verify a command routes home, a general question routes chat, and only one reply is spoken
- [ ] 5.4 Implement tool-call safety as the live HA catalog minus the denylist: verify a call outside the catalog is refused with reason `not_in_catalog`, a call matching a deny rule is refused with reason `denied_by_policy`, both are spoken and logged, and neither produces a Home Assistant side effect
- [ ] 5.5 Implement chat-only degraded mode with background retry, and verify startup and voice turns succeed with Home Assistant offline
- [ ] 5.6 Implement turn timeout and cancellation, and verify a slow generation times out with the fixed message and a cancel before a tool call performs no action
- [ ] 5.7 Add negative MCP tests (invalid JSON, missing fields, 10 MB payload, HTTP 500, timeout, wrong types), and verify each produces a clean spoken error while the service stays alive
- [ ] 5.8 Add prompt-injection tests through recognized text and Home Assistant data, and verify system instructions, tool definitions, the live catalog and the denylist file are unchanged
- [ ] 5.9 Add re-initialization tests for the MCP connection, both LLM environments and the policy watcher, and verify double init, init-after-shutdown and repeated SIGHUP leave no duplicate threads, handles or model instances
- [ ] 5.10 Implement hot reload of `/etc/gigaedge/tool_policy.yaml` on SIGHUP and the `gigaedge tool-policy check` CLI; verify a valid file logs `tool_policy_reload` with its hash and counts, an invalid file keeps the previous policy with a journal warning, and the service never writes to the policy file
- [ ] 5.11 Add contract comments to the router, dialogue, policy and Home Assistant classes, and verify the documentation gate passes

## 6. Turn logging

- [ ] 6.1 Implement `TurnLogger` with the JSONL schema and a dedicated writer thread, and verify every line parses and carries schema version, timestamps, turn ID and event type
- [ ] 6.2 Instrument recognition, both model prompts, both model responses, tool calls and TTS text, and verify logged prompts are byte-identical to the captured `prompt_text` values
- [ ] 6.3 Record stage and end-to-end latencies using the monotonic clock, and verify a clock change during a turn still yields non-negative ordered durations
- [ ] 6.4 Implement 10 MB rotation with five backups, and verify a generated workload rotates, never splits a line, keeps five backups and deletes the sixth
- [ ] 6.5 Implement failure isolation for a full or read-only disk, and verify the turn still completes with a single stderr warning
- [ ] 6.6 Enforce privacy defaults (no audio, no credentials, mode 0600), and verify a recorded token never appears in the log and the file mode is `0600`
- [ ] 6.7 Add malformed-log-input tests (invalid UTF-8, NUL bytes, 10 MB prompt, control characters), and verify the record is valid JSON or documented as dropped within bounds
- [ ] 6.8 Add concurrency tests for simultaneous writes and rotation under TSan, and verify no torn or interleaved records
- [ ] 6.9 Log the denylist version and file hash on every tool decision and emit a `tool_policy_reload` event on reload, and verify an operator can grep one event and correlate it with the same turn ID
- [ ] 6.10 Add contract comments to the logger and writer classes, and verify the documentation gate passes

## 7. Quality gates and hardening

- [ ] 7.1 Enforce the coverage gate (100% functions, 80% lines, 70% branches) in `scripts/preflight.sh`, and verify an injected uncovered function blocks the build
- [ ] 7.2 Enforce `-Wall -Wextra -Werror`, clang-tidy and include-what-you-use, and verify an injected unused include and an injected warning both fail the gate
- [ ] 7.3 Perform the dead-code and call-surface audit: enumerate every project class and method with its entry point and test, remove or justify unreachable code, and verify the audit detects an injected orphan method
- [ ] 7.4 Run ASan + UBSan on the full non-model suite, TSan on the concurrency suite and LSan on the ASan run; fix every finding in project code and the carried patch, and for third-party findings only record exact file/function exceptions in `tests/sanitizer-suppressions.txt` with an issue link and expiry date. Verify the gate passes with no blanket suppressions, and verify an injected project-code finding is not suppressible
- [ ] 7.5 Add libFuzzer targets for configuration, MCP JSON, prompt rendering, log serialization/rotation, text normalization and WAV framing with committed corpora, and verify 60-second PR runs and one-hour release runs find no crash, OOM or timeout
- [ ] 7.6 Build the red-team regression suite from the design matrix (audio, recognition text, configuration, MCP, model output, logger, initialization), and verify a seeded defect is caught and every case asserts a bounded outcome
- [ ] 7.7 Add the re-initialization suite (double init, init after shutdown, repeated start/stop, SIGTERM during load), and verify thread, handle and model counts return to baseline with LSan clean
- [ ] 7.8 Audit class documentation against the contract: purpose, ownership and lifetime, thread-safety, inputs, outputs, errors and side effects for every class, struct and public function, and verify Doxygen is clean and the review checklist is signed
- [ ] 7.9 Write `scripts/preflight.sh` in the defined order and emit `build/preflight-report.json` plus the artifact SHA-256, and verify it fails on an injected defect and passes on a clean tree
- [ ] 7.10 Implement the deployment gate that refuses a build without a matching passing report, and verify a hash mismatch and a missing report both block deployment
- [ ] 7.11 Wire preflight into CI for pull requests and extended fuzzing/model tests nightly, and verify a red run blocks the merge or deployment step

## 8. Deployment and documentation

- [ ] 8.1 Create the `systemd` unit and environment file, and verify start, stop, restart and start-at-boot with `systemctl`
- [ ] 8.2 Implement the release layout with a `current` symlink, and verify rollback to the previous release works without touching models
- [ ] 8.3 Write `readme.md` with prerequisites, cross-build and GitHub promotion path only (native Pi build rejected in D8), model provisioning, audio configuration for the Zoran/Nogatech USB ID `0573:1573`, Home Assistant setup, the denylist schema and the `tool-policy check` / `sudoedit` / `systemctl reload` / log-grep commands, service installation, verification steps, quality-gate commands, coverage and documentation policy, dependency policy, the model table with dates, thread budget and troubleshooting; verify every command block runs as written
- [ ] 8.4 Write the Pi smoke test (scripted WAV turn, one live turn and a `tool-policy check`) and verify a failing smoke test leaves the previous release active and the unit disabled
- [ ] 8.5 Follow `readme.md` on a clean Pi OS image with a fresh user, deploy the GitHub-published artifact from the cross-build stand, confirm the audio device appears as USB ID `0573:1573`, record its actual sample rate with `arecord`, and verify a first voice turn completes without undocumented steps
- [ ] 8.6 Document log location, schema, rotation and turn extraction, and verify an operator can reconstruct one complete turn from the file

## 9. Integration, measurement and acceptance

- [ ] 9.1 Measure wake, recognition, both generation paths, synthesis and end-to-end latency on the Pi with the Zoran/Nogatech mic, record the numbers, decide whether `quality48` fits the CPU budget, revisit the 120-token cap and turn timeout, and verify the final values are in the documented budget
- [ ] 9.2 Measure peak resident memory and CPU during a home turn and a chat turn, and verify the values match the documented budget
- [ ] 9.3 Run the acceptance scenarios: home command, general question, follow-up, cancel, Home Assistant offline, unintelligible audio, missing model, log rotation
- [ ] 9.4 Run a 30-minute chat soak with active cooling, and verify no thermal-throttling-induced capture drops and no unbounded memory growth
- [ ] 9.5 Build the traceability matrix from every requirement in the four specs to a passing test or recorded manual check, and verify no requirement is uncovered
- [ ] 9.6 Run preflight from a clean checkout, verify the deployment gate refuses a failing build, and verify the accepted artifact matches the report hash

## Workflow follow-up

- Archive the change after review and acceptance.
- Sync the delta specs into `openspec/specs/` when the change is archived.
