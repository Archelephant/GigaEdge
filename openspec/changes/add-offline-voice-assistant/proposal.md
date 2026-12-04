# Proposal

## Why

The project needs a fully offline Russian voice assistant for a Raspberry Pi 5 (16 GB) with a Raspberry Pi AI HAT+ 13 TOPS. Existing demos either depend on cloud services or treat the pieces (wake word, recognition, dialogue, synthesis) as separate systems with no auditable record of a turn. GigaEdge now publishes an end-to-end local stack — SDK graph, wake word, GigaAM v4 recognition, end-of-utterance, Russian TTS and a 129M function-calling LLM — that fits the target memory budget, but it is a smart-home demo: it cannot hold an open conversation, and it does not log the exact text exchanged with the model.

This change turns that stack into a deployable product: a hands-free pipeline with a two-model dialogue (GigaEdge LLM for home control, Gemma 4 E2B for conversation) and a timestamped, size-capped audit log of every stage.

## What Changes

- Add a voice pipeline on Pi 5: 16 kHz capture in 50 ms chunks, optional GigaEdge Enhance noise suppression, the fixed «Гига Ёж» wake word, end-of-utterance detection, GigaAM v4 ASR, and Russian VITS synthesis at 24 kHz.
- Add a dialogue router: home-control requests go to the GigaEdge LLM with Home Assistant tools over MCP, constrained by the live Home Assistant catalog minus an administrator-owned denylist; everything else goes to Gemma 4 E2B with retained conversation history.
- Add per-turn logging: wall-clock and monotonic timestamps, the exact ASR text, the exact prompt sent to each model, each model's response, tool calls, the exact text sent to TTS, and stage latencies, written as JSONL to a rotating file capped at 10 MB per file with five backups.
- Add a minimal build profile: a custom SDK preset with only the required modules and backends, no runtime Python, `huggingface_hub` as the only download-time dependency, and an audited dependency register that rejects unused or unjustified libraries.
- Add an engineering-quality capability: 100% function-level test coverage enforced before any deployment to the Pi, contract documentation for every class and public function, a dependency-minimization policy, dead-import/dead-code and call-surface audits, re-initialization checks, and a red-team regression suite for malformed and adversarial input.
- Add a deployment guide (`readme.md`) covering OS preparation, cross-build or native build, model layout, audio devices, thread budget, Home Assistant configuration, service supervision, verification and troubleshooting.
- Explicitly exclude: GigaEdge VQE (requires a 6-mic array), Hailo offload (the 13 TOPS HAT is vision-oriented and the SDK has no Hailo backend), multilingual TTS, custom wake-word training, and cloud fallbacks.

## Capabilities

### New Capabilities

- `voice-pipeline`: audio capture and playback, wake-word activation, end-of-utterance detection, Russian ASR and TTS, session lifecycle, and model provenance/size constraints.
- `dialogue-routing`: the decision between home control and open conversation, Home Assistant tool execution through the GigaEdge LLM, the Gemma 4 chat path, and failure handling.
- `turn-logging`: the structured audit record of each turn, exact payload capture, timestamp semantics, rotation limits, and privacy defaults.
- `code-quality`: test coverage and pre-deployment gates, class-contract documentation, dependency minimization and dead-code audits, re-initialization safety, and adversarial-input resilience.

### Modified Capabilities

None. The project has no existing specs.

## Impact

- Adds a new project tree (host application, custom SDK preset, model layout, systemd unit, `readme.md`); no existing code changes.
- Introduces external model downloads: GigaEdge-Models (~640 MB), GigaEdge-LLM `function_calling` (~91 MB) and Gemma 4 E2B QAT Q4 (~2.6 GB).
- Adds build dependencies (CMake 3.26+, GCC 11+, ONNX Runtime, TensorFlow Lite, patched llama.cpp) and runtime dependencies (ALSA, Home Assistant reachable on the LAN, MCP token).
- Adds test and analysis tooling to the build: Catch2, coverage reporting, ASan/UBSan/TSan, clang-tidy, include-what-you-use, libFuzzer, a pre-deployment gate script, and review documents; runtime dependencies are unchanged.
- Requires a small, upstreamable patch to the SDK `llm` module to expose the rendered prompt for exact logging.
- Constrains hardware: 64-bit Raspberry Pi OS, 4 cores shared by audio, ASR, TTS and LLM; the AI HAT+ is not used by this change.
