// Ed25519 signatures (RFC 8032) and SHA-512 - small, no dependencies.
// Written for Shared Cockpit after TweetNaCl (public domain, Bernstein et al.); this file: public domain too.
// Not constant-time hardened beyond TweetNaCl's design; used to check licence keys, not to keep secrets online.

#pragma once

#include <cstddef>
#include <cstdint>

namespace ed25519 {

// SHA-512 of `size` bytes.
void Sha512(std::uint8_t out[64], const std::uint8_t* data, std::size_t size);
// The public key (32 bytes) of a 32-byte secret seed.
void PublicKey(std::uint8_t publicKey[32], const std::uint8_t seed[32]);
// Signs a message: the 64-byte signature.
void Sign(std::uint8_t signature[64], const std::uint8_t* message, std::size_t size, const std::uint8_t seed[32]);
// True if `signature` signs `message` for `publicKey`.
bool Verify(const std::uint8_t signature[64], const std::uint8_t* message, std::size_t size, const std::uint8_t publicKey[32]);

} // namespace ed25519
