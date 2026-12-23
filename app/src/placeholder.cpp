#include "gigaedge/placeholder.h"

namespace gigaedge {

/**
 * @brief Implementation of the scaffold sanity function.
 *
 * Ownership/lifetime: no allocation, no ownership.
 * Thread-safety: thread-safe (returns a literal).
 * @return The constant 42.
 */
int scaffold_sanity() { return 42; }

} // namespace gigaedge
