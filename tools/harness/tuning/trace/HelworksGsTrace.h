#pragma once

#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <mutex>
#include <unordered_map>
#include <unistd.h>

namespace HelworksGs
{
/// <summary>Serializes GIF transfers, GS submissions and VSync boundaries from both emulator threads.</summary>
class Trace
{
  /// <summary>Protects whole records and their cumulative counters.</summary>
  std::mutex Lock;
  /// <summary>Exclusive Linux output stream, null when tracing is disabled.</summary>
  std::FILE* File = nullptr;
  /// <summary>Prevents writes after reporting an exhausted capture budget.</summary>
  bool Stopped = false;
  /// <summary>Counts nonempty GSState transfers.</summary>
  unsigned long long Commands = 0;
  /// <summary>Counts raw bytes consumed across all command callbacks.</summary>
  unsigned long long Bytes = 0;
  /// <summary>Counts draw calls surviving the depth-test filter.</summary>
  unsigned long long Draws = 0;
  /// <summary>Counts indices submitted with draws.</summary>
  unsigned long long Indices = 0;
  /// <summary>Counts completed GS VSyncs in process order.</summary>
  unsigned long long Fields = 0;

  /// <summary>Counts GIF headers accepted by SetTag.</summary>
  unsigned long long Tags = 0;
  /// <summary>Match EE cycles to the original MTGS slot without writing emulator state.</summary>
  std::unordered_map<const void*, unsigned long long> Clocks;

  /// <summary>Reject oversize commands and reserve space for the closing record.</summary>
  bool Reserve(unsigned size)
  {
    if (Stopped)
      return false;
    const long position = std::ftell(File);
    if (position >= 0 && size <= (16u << 20) && position + 2L * size + 1024 <= (512L << 20))
      return true;
    Stopped = true;
    std::fputs("{\"event\":\"limit\"}\n", File);
    std::fflush(File);
    std::fputs("HELWORKS_PS2_TRACE capture limit or seek error\n", stderr);
    return false;
  }

  /// <summary>Finish the VSync or exit record with a checkable snapshot of GS activity.</summary>
  void Snapshot()
  {
    std::fprintf(File, ",\"fields\":%llu,\"commands\":%llu,\"bytes\":%llu,"
                       "\"tags\":%llu,\"draws\":%llu,\"indices\":%llu}\n",
                 Fields, Commands, Bytes, Tags, Draws, Indices);
    if (std::fflush(File) || std::ferror(File))
    {
      Stopped = true;
      std::fputs("HELWORKS_PS2_TRACE write error\n", stderr);
    }
  }

  /// <summary>Append hexadecimal bytes to a record in bounded chunks.</summary>
  void Hex(const unsigned char* data, unsigned size)
  {
    constexpr char digits[] = "0123456789abcdef";
    char buffer[4096];
    unsigned used = 0;
    for (unsigned i = 0; i < size; ++i)
    {
      buffer[used++] = digits[data[i] >> 4];
      buffer[used++] = digits[data[i] & 15];
      if (used == sizeof(buffer))
      {
        std::fwrite(buffer, 1, used, File);
        used = 0;
      }
    }
    std::fwrite(buffer, 1, used, File);
    std::fputs("\"}\n", File);
  }

public:
  /// <summary>Create a private trace only when given an unused absolute path.</summary>
  Trace()
  {
    const char* path = std::getenv("HELWORKS_PS2_TRACE");
    if (!path || !*path)
      return;
    if (*path == '/')
    {
      const int fd = ::open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
      if (fd >= 0)
      {
        File = ::fdopen(fd, "w");
        if (!File)
          ::close(fd);
      }
    }
    if (!File)
    {
      std::fputs("HELWORKS_PS2_TRACE requires a new absolute output path\n", stderr);
      return;
    }
    std::fputs("{\"event\":\"start\",\"schema\":\"helworks.ps2.gif.v1\"}\n", File);
  }

  /// <summary>Seal the stream on normal process termination only.</summary>
  ~Trace()
  {
    if (!File)
      return;
    if (!Stopped)
    {
      std::fputs("{\"event\":\"end\"", File);
      Snapshot();
    }
    if (std::fclose(File))
      std::fputs("HELWORKS_PS2_TRACE close error\n", stderr);
  }

  /// <summary>Share a single stream across both translation units without locking disabled calls.</summary>
  static Trace* Get()
  {
    static Trace instance;
    return instance.File ? &instance : nullptr;
  }

  /// <summary>Record the actual header at each parser transition, even for split transfers.</summary>
  void Tag(unsigned path, const unsigned char* data, unsigned offset)
  {
    const std::lock_guard guard(Lock);
    if (!Reserve(16))
      return;
    ++Tags;
    std::fprintf(File, "{\"event\":\"tag\",\"command\":%llu,\"path\":%u,\"offset\":%u,\"hex\":\"",
                 Commands + 1, path, offset);
    Hex(data, 16);
  }

  /// <summary>Capture exactly the consumed portion before path zero wrap handling.</summary>
  void Transfer(unsigned path, const unsigned char* data, unsigned size)
  {
    const std::lock_guard guard(Lock);
    if (!Reserve(size))
      return;
    Bytes += size;
    std::fprintf(File, "{\"event\":\"transfer\",\"command\":%llu,\"path\":%u,\"size\":%u,\"hex\":\"",
                 ++Commands, path, size);
    Hex(data, size);
  }

  /// <summary>Observe primitive type and index count immediately before GSState calls Draw.</summary>
  void Draw(unsigned primitive, unsigned indices)
  {
    const std::lock_guard guard(Lock);
    if (!Reserve(0))
      return;
    Indices += indices;
    std::fprintf(File, "{\"event\":\"draw\",\"draw\":%llu,\"primitive\":%u,\"indices\":%u}\n",
                 ++Draws, primitive, indices);
  }

  /// <summary>Sample the EE counter on the posting thread and keep it outside the ring.</summary>
  void Post(const void* slot, unsigned long long ticks)
  {
    const std::lock_guard guard(Lock);
    if (!Stopped)
      Clocks[slot] = ticks;
  }

  /// <summary>Consume the matching EE timestamp once the GS thread has completed VSync.</summary>
  void VSync(const void* slot, unsigned field, bool written)
  {
    const std::lock_guard guard(Lock);
    if (!Reserve(0))
      return;
    const auto clock = Clocks.find(slot);
    if (clock == Clocks.end())
    {
      Stopped = true;
      std::fputs("{\"event\":\"error\"}\n", File);
      std::fflush(File);
      return;
    }
    ++Fields;
    std::fprintf(File, "{\"event\":\"vsync\",\"ticks\":%llu,\"field\":%u,\"written\":%s",
                 clock->second, field, written ? "true" : "false");
    Clocks.erase(clock);
    Snapshot();
  }
};
}  // namespace HelworksGs
