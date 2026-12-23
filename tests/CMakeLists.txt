include(FetchContent)

# Pin Catch2 for reproducible test harness (task 1.8).
FetchContent_Declare(
  Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG v3.7.1
)
FetchContent_MakeAvailable(Catch2)

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)

add_executable(gigaedge_tests
  test_placeholder.cpp
  test_tool_policy.cpp
)
target_link_libraries(gigaedge_tests PRIVATE gigaedge_host Catch2::Catch2WithMain)
target_compile_options(gigaedge_tests PRIVATE
  $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic>
)

include(CTest)
include(Catch)
catch_discover_tests(gigaedge_tests)
