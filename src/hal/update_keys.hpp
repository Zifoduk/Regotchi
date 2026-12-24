// The public keys an update's manifest must be signed with (src/hal/update_package.hpp). The private halves never
// go in the repository: tools/make_update.py signs with yours, from ~/.config/tamagotchi/update_signing_key.txt, and
// --new-key made it and wrote kUpdateKey here. A firmware takes updates signed with the keys it was built with, so
// changing kUpdateKey means putting the next firmware on each device by cable.
#pragma once
#include <cstdint>

namespace hal {

inline constexpr uint8_t kUpdateKey[32] = {0x00, 0x7f, 0xd8, 0xcb, 0x72, 0x20, 0xf6, 0x35, 0x20, 0xe8, 0x99,
                                           0xc0, 0x9a, 0x60, 0x1d, 0x90, 0x1b, 0x77, 0xac, 0x61, 0x8d, 0x8b,
                                           0x9e, 0xf2, 0x4c, 0x1c, 0xa7, 0x56, 0xbc, 0xea, 0x45, 0x38};

#ifdef PET_TRUST_TEST_KEY
// The tests' key (tests/update_test_key.txt, private half and all): only the simulator and the unit tests trust it,
// so the smoke test can sign the updates it makes. The board's firmware is never built with it.
inline constexpr uint8_t kUpdateTestKey[32] = {0x89, 0xfc, 0xfb, 0x75, 0xb4, 0x3e, 0x26, 0x09, 0xf0, 0xd7, 0x61,
                                               0x62, 0xcb, 0x42, 0xe8, 0xfa, 0xba, 0x55, 0x15, 0x86, 0xae, 0xf4,
                                               0xfc, 0xdb, 0x74, 0x02, 0xc3, 0x8d, 0xb3, 0xb5, 0x40, 0xc6};
inline constexpr const uint8_t* kTrustedUpdateKeys[] = {kUpdateKey, kUpdateTestKey};
#else
inline constexpr const uint8_t* kTrustedUpdateKeys[] = {kUpdateKey};
#endif

} // namespace hal
