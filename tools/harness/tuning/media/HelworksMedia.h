// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace HelworksMedia
{
/// Read a canonical decimal multiplier once when initializing the device profile.
inline unsigned Factor(const char* key)
{
  const char* raw = std::getenv(key);
  if (!raw)
    return 1;
  const std::string_view value(raw);
  if (value.size() == 1 && value[0] >= '1' && value[0] <= '9')
    return value[0] - '0';
  if (value.size() == 2 && value[0] == '1' && value[1] >= '0' && value[1] <= '6')
    return 10 + value[1] - '0';
  std::fprintf(stderr, "Invalid %s, expected 1..16. Using 1.\n", key);
  return 1;
}

/// Round fractional IOP cycles upward without overflowing at UINT_MAX.
constexpr unsigned Delay(unsigned cycles, unsigned factor)
{
  return cycles / factor + (cycles % factor != 0);
}

/// Bound an extended DVD by the 24-bit raw address including the sector base.
constexpr unsigned SectorLimit(unsigned capacity)
{
  return std::min(2298496u * capacity, 0x1000000u - 0x30000u);
}

/// Keep PCSX2's stock image policy unless an extended disc is requested.
inline unsigned Capacity()
{
  static const unsigned factor = Factor("HELWORKS_PS2_DVD_CAPACITY");
  return factor;
}

/// Normalize oversized DVD radii to avoid negative CLV rotation at high LSNs.
inline unsigned Geometry(unsigned sectors)
{
  return Capacity() == 1 ? 2298496u : std::clamp(sectors, 2298496u, SectorLimit(Capacity()));
}

/// Log bounded samples of timing calculations requested by the trial.
inline unsigned Measure(const char* operation, unsigned cycles, unsigned factor, unsigned& count)
{
  const unsigned result = Delay(cycles, factor);
  static const bool trace = std::getenv("HELWORKS_PS2_MEDIA_TRACE") != nullptr;
  if (trace && count < 32)
  {
    ++count;
    std::fprintf(stderr, "HELWORKS_PS2_MEDIA %s %u %u %u\n", operation, cycles, factor, result);
  }
  return result;
}

/// Scale a sector fetch or buffered DMA contribution before scheduling the event.
inline unsigned Read(unsigned cycles)
{
  static const unsigned factor = Factor("HELWORKS_PS2_DVD_READ");
  static thread_local unsigned samples = 0;
  return Measure("read", cycles, factor, samples);
}

/// Scale head and rotational waits without changing spindle RPM.
inline unsigned Seek(unsigned cycles)
{
  static const unsigned factor = Factor("HELWORKS_PS2_DVD_SEEK");
  static thread_local unsigned samples = 0;
  return Measure("seek", cycles, factor, samples);
}

/// Count PS2 card reads during the synchronous DMA11 call.
inline thread_local unsigned card_reads = 0;
/// Count PS2 card writes and erase requests in that same batch.
inline thread_local unsigned card_writes = 0;

/// Discard counts from earlier DMA or direct CPU transfers.
inline void BeginTransfer()
{
  card_reads = 0;
  card_writes = 0;
}

/// Partition the original DMA11 delay proportionally, preserving unrelated blocks.
constexpr unsigned Transfer(unsigned cycles, unsigned blocks, unsigned reads, unsigned writes,
                           unsigned read_factor, unsigned write_factor)
{
  if (!blocks || reads > blocks || writes > blocks - reads)
    return cycles;
  const unsigned r = static_cast<unsigned>((std::uint64_t{cycles} * reads) / blocks);
  const unsigned w = static_cast<unsigned>((std::uint64_t{cycles} * writes) / blocks);
  return cycles - r - w + Delay(r, read_factor) + Delay(w, write_factor);
}

/// Apply only the command mix observed during this batch on the IOP thread.
inline int CardDelay(int cycles, unsigned blocks)
{
  if (cycles <= 0 || (!card_reads && !card_writes))
    return cycles;
  static const unsigned read = Factor("HELWORKS_PS2_CARD_READ");
  static const unsigned write = Factor("HELWORKS_PS2_CARD_WRITE");
  return static_cast<int>(Transfer(cycles, blocks, card_reads, card_writes, read, write));
}
} // namespace HelworksMedia
