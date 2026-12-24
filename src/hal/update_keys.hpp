// The public keys an update's manifest must be signed with (src/hal/update_package.hpp). The private halves never
// go in the repository; tools/make_update.py --new-key makes them and writes their public halves here.
//   kUpdateKey   the master key, only on your computer: ~/.config/tamagotchi/update_signing_key.txt
//   kReleaseKey  GitHub Actions' key, a secret of the "release" environment (.github/workflows/release.yml)
// A firmware takes updates signed with the keys it was built with. So if kReleaseKey leaks, a release signed with the
// master key and built with a new kReleaseKey stops the old one; changing kUpdateKey too soon needs a cable.
#pragma once
#include <cstdint>

namespace hal {

inline constexpr uint8_t kUpdateKey[32] = {0x00, 0x7f, 0xd8, 0xcb, 0x72, 0x20, 0xf6, 0x35, 0x20, 0xe8, 0x99,
                                           0xc0, 0x9a, 0x60, 0x1d, 0x90, 0x1b, 0x77, 0xac, 0x61, 0x8d, 0x8b,
                                           0x9e, 0xf2, 0x4c, 0x1c, 0xa7, 0x56, 0xbc, 0xea, 0x45, 0x38};

inline constexpr uint8_t kReleaseKey[32] = {0xa0, 0x61, 0xdd, 0x46, 0x38, 0x59, 0x52, 0x46, 0x25, 0x4e, 0x40,
                                            0x4c, 0xc8, 0xfe, 0x04, 0xaa, 0xed, 0xb8, 0xa3, 0x96, 0x97, 0x9d,
                                            0xf2, 0x10, 0x66, 0x4b, 0xe9, 0x10, 0xe0, 0x46, 0xab, 0x5f};

#ifdef PET_TRUST_TEST_KEY
// The tests' key (tests/update_test_key.txt, private half and all): only the simulator and the unit tests trust it,
// so the smoke test can sign the updates it makes. The board's firmware is never built with it.
inline constexpr uint8_t kUpdateTestKey[32] = {0x89, 0xfc, 0xfb, 0x75, 0xb4, 0x3e, 0x26, 0x09, 0xf0, 0xd7, 0x61,
                                               0x62, 0xcb, 0x42, 0xe8, 0xfa, 0xba, 0x55, 0x15, 0x86, 0xae, 0xf4,
                                               0xfc, 0xdb, 0x74, 0x02, 0xc3, 0x8d, 0xb3, 0xb5, 0x40, 0xc6};
inline constexpr const uint8_t* kTrustedUpdateKeys[] = {kUpdateKey, kReleaseKey, kUpdateTestKey};
#else
inline constexpr const uint8_t* kTrustedUpdateKeys[] = {kUpdateKey, kReleaseKey};
#endif

} // namespace hal
