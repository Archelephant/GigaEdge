#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace gigaedge {

/**
 * @brief Computes a SHA-256 digest over a byte buffer (audit hashes for policy files).
 *
 * Ownership/lifetime: stateless free function; no allocation beyond its return value.
 * Thread-safety: thread-safe (no shared mutable state).
 * Preconditions: `data` may be null only when `size == 0`.
 * Postconditions: none (no side effects).
 * Error behavior: cannot fail; returns the digest of the empty input when size == 0.
 *
 * @param data Pointer to the input bytes.
 * @param size Number of input bytes.
 * @return 32-byte SHA-256 digest as a std::array.
 */
std::array<uint8_t, 32> sha256_bytes(const uint8_t* data, size_t size);

/**
 * @brief Formats a SHA-256 digest as 64 lowercase hexadecimal characters.
 *
 * Ownership/lifetime: returns an owning string.
 * Thread-safety: thread-safe (pure function).
 * Preconditions: none.
 * Postconditions: none.
 * Error behavior: cannot fail.
 *
 * @param digest 32-byte digest produced by sha256_bytes().
 * @return Lowercase hex representation of the digest.
 */
std::string sha256_hex(const std::array<uint8_t, 32>& digest);

/**
 * @brief Convenience wrapper computing the lowercase hex SHA-256 of a string.
 *
 * Ownership/lifetime: returns an owning string.
 * Thread-safety: thread-safe.
 * Preconditions: none.
 * Postconditions: none.
 * Error behavior: cannot fail.
 *
 * @param input Arbitrary byte string (may contain NUL).
 * @return Lowercase hex SHA-256 digest.
 */
std::string sha256_hex(const std::string& input);

} // namespace gigaedge
