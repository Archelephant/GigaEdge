cmake_minimum_required(VERSION 3.24)
project(gigaedge_voice_assistant LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(GIGAEDGE_BUILD_TESTS "Build tests" ON)
option(GIGAEDGE_ENABLE_COVERAGE "Enable coverage flags (Debug/coverage builds)" OFF)

if(GIGAEDGE_ENABLE_COVERAGE)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(--coverage -O0 -g)
    add_link_options(--coverage)
  endif()
endif()

add_library(gigaedge_core INTERFACE)
target_include_directories(gigaedge_core INTERFACE
  ${CMAKE_CURRENT_SOURCE_DIR}/app/include
)

# Host support library (no external runtime dependencies).
add_library(gigaedge_host STATIC
  app/src/placeholder.cpp
  app/src/sha256.cpp
  app/src/tool_policy.cpp
)
target_include_directories(gigaedge_host PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/app/include
)
target_link_libraries(gigaedge_host PUBLIC gigaedge_core)
target_compile_options(gigaedge_host PRIVATE
  $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic>
)

if(GIGAEDGE_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
