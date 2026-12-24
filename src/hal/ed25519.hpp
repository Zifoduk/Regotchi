// Ed25519 signatures (RFC 8032), to check that an update was made by you (src/hal/update_package.hpp): only the
// holder of the private key, kept on your computer by tools/make_update.py, can sign a manifest the device accepts.
// Plain C++ after TweetNaCl (public domain): small and the same on the simulator and the board, not fast (checking
// a signature takes a fraction of a second on the board, once per update). Tested in tests/test_core.cpp against
// RFC 8032's test vectors and against signatures made by tools/make_update.py.
//
// Numbers mod 2^255 - 19 are 16 limbs of 16 bits (Field); points are in extended coordinates (X, Y, Z, T).
// verify() is what the device needs; sign() and public_key() are for the tests, which make their own updates.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "hal/sha512.hpp"

namespace hal::ed25519 {

namespace detail {

using Field = int64_t[16];

constexpr int64_t kZero[16] = {0};
constexpr int64_t kOne[16] = {1};
constexpr int64_t kD[16] = {0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
                            0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203};
constexpr int64_t kD2[16] = {0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
                             0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406};
constexpr int64_t kBaseX[16] = {0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
                                0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169};
constexpr int64_t kBaseY[16] = {0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
                                0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};
constexpr int64_t kSqrtMinus1[16] = {0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
                                     0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};
// The group's order L, a byte at a time.
constexpr int64_t kOrder[32] = {0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7,
                                0xa2, 0xde, 0xf9, 0xde, 0x14, 0,    0,    0,    0,    0,    0,
                                0,    0,    0,    0,    0,    0,    0,    0,    0,    0x10};

inline void copy(Field out, const int64_t* a) {
  for (int i = 0; i < 16; i++) out[i] = a[i];
}

inline void carry(Field o) {
  for (int i = 0; i < 16; i++) {
    o[i] += (int64_t)1 << 16;
    int64_t c = o[i] >> 16;
    o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
    o[i] -= c << 16;
  }
}

// Swaps p and q when b is 1, in the same time either way.
inline void select(Field p, Field q, int b) {
  int64_t mask = ~(int64_t)(b - 1);
  for (int i = 0; i < 16; i++) {
    int64_t t = mask & (p[i] ^ q[i]);
    p[i] ^= t;
    q[i] ^= t;
  }
}

inline void pack(uint8_t out[32], const int64_t* n) {
  Field m, t;
  copy(t, n);
  carry(t);
  carry(t);
  carry(t);
  for (int j = 0; j < 2; j++) {
    m[0] = t[0] - 0xffed;
    for (int i = 1; i < 15; i++) {
      m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
      m[i - 1] &= 0xffff;
    }
    m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
    int b = (int)((m[15] >> 16) & 1);
    m[14] &= 0xffff;
    select(t, m, 1 - b);
  }
  for (int i = 0; i < 16; i++) {
    out[2 * i] = (uint8_t)(t[i] & 0xff);
    out[2 * i + 1] = (uint8_t)(t[i] >> 8);
  }
}

inline bool equal(const int64_t* a, const int64_t* b) {
  uint8_t x[32], y[32];
  pack(x, a);
  pack(y, b);
  return std::memcmp(x, y, 32) == 0;
}

inline int parity(const int64_t* a) {
  uint8_t d[32];
  pack(d, a);
  return d[0] & 1;
}

inline void unpack(Field o, const uint8_t n[32]) {
  for (int i = 0; i < 16; i++) o[i] = n[2 * i] + ((int64_t)n[2 * i + 1] << 8);
  o[15] &= 0x7fff;
}

inline void add(Field o, const int64_t* a, const int64_t* b) {
  for (int i = 0; i < 16; i++) o[i] = a[i] + b[i];
}

inline void subtract(Field o, const int64_t* a, const int64_t* b) {
  for (int i = 0; i < 16; i++) o[i] = a[i] - b[i];
}

inline void multiply(Field o, const int64_t* a, const int64_t* b) {
  int64_t t[31] = {0};
  for (int i = 0; i < 16; i++)
    for (int j = 0; j < 16; j++) t[i + j] += a[i] * b[j];
  for (int i = 0; i < 15; i++) t[i] += 38 * t[i + 16];
  for (int i = 0; i < 16; i++) o[i] = t[i];
  carry(o);
  carry(o);
}

inline void square(Field o, const int64_t* a) {
  multiply(o, a, a);
}

inline void invert(Field o, const int64_t* in) {
  Field c;
  copy(c, in);
  for (int a = 253; a >= 0; a--) {
    square(c, c);
    if (a != 2 && a != 4) multiply(c, c, in);
  }
  copy(o, c);
}

// in ^ ((p - 5) / 8), for square roots.
inline void pow2523(Field o, const int64_t* in) {
  Field c;
  copy(c, in);
  for (int a = 250; a >= 0; a--) {
    square(c, c);
    if (a != 1) multiply(c, c, in);
  }
  copy(o, c);
}

using Point = Field[4];

inline void point_add(Point p, Point q) {
  Field a, b, c, d, t, e, f, g, h;
  subtract(a, p[1], p[0]);
  subtract(t, q[1], q[0]);
  multiply(a, a, t);
  add(b, p[0], p[1]);
  add(t, q[0], q[1]);
  multiply(b, b, t);
  multiply(c, p[3], q[3]);
  multiply(c, c, kD2);
  multiply(d, p[2], q[2]);
  add(d, d, d);
  subtract(e, b, a);
  subtract(f, d, c);
  add(g, d, c);
  add(h, b, a);
  multiply(p[0], e, f);
  multiply(p[1], h, g);
  multiply(p[2], g, f);
  multiply(p[3], e, h);
}

inline void point_swap(Point p, Point q, int b) {
  for (int i = 0; i < 4; i++) select(p[i], q[i], b);
}

inline void point_pack(uint8_t out[32], Point p) {
  Field tx, ty, zi;
  invert(zi, p[2]);
  multiply(tx, p[0], zi);
  multiply(ty, p[1], zi);
  pack(out, ty);
  out[31] ^= (uint8_t)(parity(tx) << 7);
}

// p = s * q (q is used up).
inline void scalar_multiply(Point p, Point q, const uint8_t s[32]) {
  copy(p[0], kZero);
  copy(p[1], kOne);
  copy(p[2], kOne);
  copy(p[3], kZero);
  for (int i = 255; i >= 0; i--) {
    int b = (s[i / 8] >> (i & 7)) & 1;
    point_swap(p, q, b);
    point_add(q, p);
    point_add(p, p);
    point_swap(p, q, b);
  }
}

inline void scalar_multiply_base(Point p, const uint8_t s[32]) {
  Point q;
  copy(q[0], kBaseX);
  copy(q[1], kBaseY);
  copy(q[2], kOne);
  multiply(q[3], kBaseX, kBaseY);
  scalar_multiply(p, q, s);
}

// r = x mod L, for x a 64-byte number (its bytes in x, each may hold more than 8 bits on the way).
inline void mod_order(uint8_t r[32], int64_t x[64]) {
  for (int i = 63; i >= 32; i--) {
    int64_t c = 0;
    int j;
    for (j = i - 32; j < i - 12; j++) {
      x[j] += c - 16 * x[i] * kOrder[j - (i - 32)];
      c = (x[j] + 128) >> 8;
      x[j] -= c * 256;
    }
    x[j] += c;
    x[i] = 0;
  }
  int64_t c = 0;
  for (int j = 0; j < 32; j++) {
    x[j] += c - (x[31] >> 4) * kOrder[j];
    c = x[j] >> 8;
    x[j] &= 255;
  }
  for (int j = 0; j < 32; j++) x[j] -= c * kOrder[j];
  for (int i = 0; i < 32; i++) {
    x[i + 1] += x[i] >> 8;
    r[i] = (uint8_t)(x[i] & 255);
  }
}

inline void reduce(uint8_t r[64]) {
  int64_t x[64];
  for (int i = 0; i < 64; i++) x[i] = r[i];
  std::memset(r, 0, 64);
  mod_order(r, x);
}

// r = -A for the public key's point A. False if the key isn't a point on the curve.
inline bool unpack_negative(Point r, const uint8_t key[32]) {
  Field t, check, num, den, den2, den4, den6;
  copy(r[2], kOne);
  unpack(r[1], key);
  square(num, r[1]);
  multiply(den, num, kD);
  subtract(num, num, r[2]);
  add(den, r[2], den);
  square(den2, den);
  square(den4, den2);
  multiply(den6, den4, den2);
  multiply(t, den6, num);
  multiply(t, t, den);
  pow2523(t, t);
  multiply(t, t, num);
  multiply(t, t, den);
  multiply(t, t, den);
  multiply(r[0], t, den);
  square(check, r[0]);
  multiply(check, check, den);
  if (!equal(check, num)) multiply(r[0], r[0], kSqrtMinus1);
  square(check, r[0]);
  multiply(check, check, den);
  if (!equal(check, num)) return false;
  if (parity(r[0]) == (key[31] >> 7)) subtract(r[0], kZero, r[0]);
  multiply(r[3], r[0], r[1]);
  return true;
}

// The secret scalar and the nonce prefix from a 32-byte private key (seed).
inline void expand(const uint8_t seed[32], uint8_t out[64]) {
  Sha512 sha;
  sha.add(seed, 32);
  sha.finish(out);
  out[0] &= 248;
  out[31] &= 127;
  out[31] |= 64;
}

} // namespace detail

// Whether signature is key's signature of message.
inline bool verify(const uint8_t signature[64], const void* message, size_t size, const uint8_t key[32]) {
  using namespace detail;
  if (signature[63] & 0xe0) return false; // S must be below L: a quick check that rules out most altered signatures
  Point p, q;
  if (!unpack_negative(q, key)) return false;
  uint8_t h[64];
  Sha512 sha;
  sha.add(signature, 32);
  sha.add(key, 32);
  sha.add(message, size);
  sha.finish(h);
  reduce(h);
  scalar_multiply(p, q, h); // -h * A
  scalar_multiply_base(q, signature + 32);
  point_add(p, q); // S * B - h * A, which is R for a good signature
  uint8_t r[32];
  point_pack(r, p);
  return std::memcmp(r, signature, 32) == 0;
}

// The public key that goes with a private key (seed).
inline void public_key(const uint8_t seed[32], uint8_t key[32]) {
  using namespace detail;
  uint8_t d[64];
  expand(seed, d);
  Point p;
  scalar_multiply_base(p, d);
  point_pack(key, p);
}

// Signs message with the private key (seed). For the tests: the device never signs.
inline void sign(const uint8_t seed[32], const void* message, size_t size, uint8_t signature[64]) {
  using namespace detail;
  uint8_t d[64], r[64], h[64], key[32];
  expand(seed, d);
  public_key(seed, key);
  Sha512 nonce;
  nonce.add(d + 32, 32);
  nonce.add(message, size);
  nonce.finish(r);
  reduce(r);
  Point p;
  scalar_multiply_base(p, r);
  point_pack(signature, p);
  Sha512 challenge;
  challenge.add(signature, 32);
  challenge.add(key, 32);
  challenge.add(message, size);
  challenge.finish(h);
  reduce(h);
  int64_t x[64] = {0};
  for (int i = 0; i < 32; i++) x[i] = r[i];
  for (int i = 0; i < 32; i++)
    for (int j = 0; j < 32; j++) x[i + j] += h[i] * (int64_t)d[j];
  mod_order(signature + 32, x);
}

} // namespace hal::ed25519
