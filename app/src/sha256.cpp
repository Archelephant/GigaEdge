#include "gigaedge/sha256.hpp"

#include <cstring>

namespace gigaedge {
namespace {

constexpr std::array<uint8_t, 32> kInitialState = {
    0x6a, 0x09, 0xe6, 0x67, 0xbb, 0x67, 0xae, 0x85,
    0x3c, 0x6e, 0xf3, 0x72, 0xa5, 0x4f, 0xf5, 0x3a,
    0x51, 0x0e, 0x52, 0x7f, 0x9b, 0x05, 0x68, 0x8c,
    0x1f, 0x83, 0xd9, 0xab, 0x5b, 0xe0, 0xcd, 0x19,
};

constexpr std::array<uint32_t, 64> kRoundConstants = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

inline uint32_t rotr(uint32_t value, unsigned bits) {
  return (value >> bits) | (value << (32u - bits));
}

/**
 * @brief Compresses one 64-byte block into the SHA-256 state.
 *
 * Ownership/lifetime: operates on a caller-owned state array.
 * Thread-safety: thread-safe on distinct state arrays.
 * Preconditions: `block` points to at least 64 bytes; `state` has 8 words.
 * Postconditions: `state` is updated in place.
 * Error behavior: cannot fail.
 *
 * @param state Current 8-word hashing state.
 * @param block 64-byte input block.
 */
void compress_block(std::array<uint32_t, 8>& state, const uint8_t* block) {
  std::array<uint32_t, 64> w{};
  for (size_t i = 0; i < 16; ++i) {
    w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
           (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
           (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
           static_cast<uint32_t>(block[i * 4 + 3]);
  }
  for (size_t i = 16; i < 64; ++i) {
    const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
    const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
  uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
  for (size_t i = 0; i < 64; ++i) {
    const uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
    const uint32_t ch = (e & f) ^ ((~e) & g);
    const uint32_t temp1 = h + s1 + ch + kRoundConstants[i] + w[i];
    const uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
    const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
    const uint32_t temp2 = s0 + maj;
    h = g;
    g = f;
    f = e;
    e = d + temp1;
    d = c;
    c = b;
    b = a;
    a = temp1 + temp2;
  }
  state[0] += a;
  state[1] += b;
  state[2] += c;
  state[3] += d;
  state[4] += e;
  state[5] += f;
  state[6] += g;
  state[7] += h;
}

} // namespace

std::array<uint8_t, 32> sha256_bytes(const uint8_t* data, size_t size) {
  std::array<uint32_t, 8> state{};
  for (size_t i = 0; i < 8; ++i) {
    state[i] = (static_cast<uint32_t>(kInitialState[i * 4]) << 24) |
               (static_cast<uint32_t>(kInitialState[i * 4 + 1]) << 16) |
               (static_cast<uint32_t>(kInitialState[i * 4 + 2]) << 8) |
               static_cast<uint32_t>(kInitialState[i * 4 + 3]);
  }
  const uint8_t* ptr = data;
  size_t remaining = size;
  std::array<uint8_t, 64> block{};
  while (remaining >= 64) {
    compress_block(state, ptr);
    ptr += 64;
    remaining -= 64;
  }
  std::memcpy(block.data(), ptr, remaining);
  block[remaining] = 0x80;
  if (remaining >= 56) {
    compress_block(state, block.data());
    block.fill(0);
  }
  const uint64_t bit_len = static_cast<uint64_t>(size) * 8u;
  for (size_t i = 0; i < 8; ++i) {
    block[56 + i] = static_cast<uint8_t>((bit_len >> (56 - 8 * i)) & 0xffu);
  }
  compress_block(state, block.data());

  std::array<uint8_t, 32> digest{};
  for (size_t i = 0; i < 8; ++i) {
    digest[i * 4] = static_cast<uint8_t>((state[i] >> 24) & 0xffu);
    digest[i * 4 + 1] = static_cast<uint8_t>((state[i] >> 16) & 0xffu);
    digest[i * 4 + 2] = static_cast<uint8_t>((state[i] >> 8) & 0xffu);
    digest[i * 4 + 3] = static_cast<uint8_t>(state[i] & 0xffu);
  }
  return digest;
}

std::string sha256_hex(const std::array<uint8_t, 32>& digest) {
  static constexpr char kHex[] = "0123456789abcdef";
  std::string out;
  out.reserve(64);
  for (uint8_t byte : digest) {
    out.push_back(kHex[byte >> 4]);
    out.push_back(kHex[byte & 0x0fu]);
  }
  return out;
}

std::string sha256_hex(const std::string& input) {
  const auto* ptr = reinterpret_cast<const uint8_t*>(input.data());
  return sha256_hex(sha256_bytes(input.empty() ? nullptr : ptr, input.size()));
}

} // namespace gigaedge
