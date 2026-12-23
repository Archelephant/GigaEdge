#pragma once

namespace gigaedge {

/**
 * @brief Stable scaffold value used to verify the CTest/Catch2 wiring before
 *        host components land.
 *
 * Ownership/lifetime: free function with no allocated state.
 * Thread-safety: thread-safe (pure function, no shared state).
 * Preconditions: none.
 * Postconditions: none (no side effects).
 * Error behavior: cannot fail.
 *
 * @return The constant 42.
 */
int scaffold_sanity();

} // namespace gigaedge
