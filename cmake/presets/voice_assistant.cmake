# GigaEdge voice assistant preset (D1): only modules/backends required by the
# offline Russian pipeline. Excludes fst, ncnn and the virtual-house web UI.
# Keep this list minimal; every linked dependency must be justified in
# docs/dependencies.md and pass the link-map audit (task 2.7 / 7.3).
#
# Variable names follow the GigaEdge SDK preset convention
# (see third_party/giga-edge-sdk/cmake/presets/offline_assistant.cmake).

set(MODULES
  assistant_core
  audio
  audio_io
  common
  enhance
  events
  features
  function_calling
  llm
  mcp
  mcp_http
  model
  personalization
  smart_home_ha
  spotter
  synthesis_text
  tts
  web
  web_transport_curl
)

set(TFLITE_ENABLED ON)       # spotter: tflite
set(ONNXRUNTIME_ENABLED ON)  # asr / eou / tts / enhance: onnx
set(USE_VITS_BACKEND ON)     # tts: VITS voices
set(LLAMA_CPP_ENABLED ON)    # function_calling + chat: gguf via patched llama.cpp
