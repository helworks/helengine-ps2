// SPDX-License-Identifier: GPL-3.0-or-later
#include "HelworksMedia.h"

#include <cassert>
#include <string>

/// Set a test-only process variable on Windows or POSIX hosts.
void SetFactor(const char* key, const char* value)
{
#ifdef _WIN32
  assert(_putenv_s(key, value) == 0);
#else
  assert(setenv(key, value, 1) == 0);
#endif
}

/// Exercise every speed, rounding boundaries, device isolation and address limits.
int main()
{
  using namespace HelworksMedia;
  static_assert(SectorLimit(2) == 4596992);
  static_assert(SectorLimit(16) == 0xfd0000);
  static_assert(Transfer(100, 4, 1, 1, 4, 16) == 59);
  static_assert(Transfer(100, 4, 0, 0, 4, 16) == 100);
  static_assert(Transfer(1, 1, 1, 0, 16, 1) == 1);
  static_assert(Transfer(128, 8, 4, 4, 1, 1) == 128);
  static_assert(Delay(UINT32_MAX, 16) == (1u << 28));
  for (unsigned speed = 1; speed <= 16; ++speed)
  {
    SetFactor("TEST_SPEED", std::to_string(speed).c_str());
    assert(Factor("TEST_SPEED") == speed);
    assert(Delay(0, speed) == 0);
    assert(Delay(1, speed) == 1);
    assert(Delay(speed * 2, speed) == 2);
    assert(Delay(speed * 2 + 1, speed) == 3);
  }
  for (const auto* bad : {"0", "01", "17", "2x", "+2", " 2"})
  {
    SetFactor("TEST_SPEED", bad);
    assert(Factor("TEST_SPEED") == 1);
  }
  SetFactor("HELWORKS_PS2_DVD_READ", "4");
  SetFactor("HELWORKS_PS2_DVD_SEEK", "8");
  SetFactor("HELWORKS_PS2_DVD_CAPACITY", "4");
  SetFactor("HELWORKS_PS2_CARD_READ", "4");
  SetFactor("HELWORKS_PS2_CARD_WRITE", "8");
  assert(Read(15) == 4 && Seek(15) == 2);
  assert(Geometry(0) == 2298496);
  assert(Geometry(4596992) == 4596992);
  BeginTransfer();
  ++card_reads;
  ++card_writes;
  assert(CardDelay(128, 4) == 76);
  BeginTransfer();
  assert(CardDelay(128, 4) == 128);
}
