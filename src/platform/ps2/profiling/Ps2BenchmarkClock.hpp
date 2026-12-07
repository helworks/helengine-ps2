#pragma once
#include <cstdint>

namespace helengine::ps2 {
// Borrows the initialized PS2SDK timer. It never changes the global timer or IRQ policy.
class Ps2BenchmarkClock final {
public:
    using RawReader = std::uint64_t (*)();
    using PrescalerReader = std::int32_t (*)();
    enum Fault : std::uint32_t {
        NotArmed = 1u, SdkError = 2u, WrongPrescaler = 4u,
        Regression = 8u, MissingReader = 16u
    };
    Ps2BenchmarkClock(RawReader rawReader, PrescalerReader prescalerReader)
        : ReadRaw(rawReader), ReadPrescaler(prescalerReader) {}
    bool Arm() {
        if (FaultMask) return false;
        if (ReadRaw == nullptr || ReadPrescaler == nullptr) {
            FaultMask |= MissingReader;
            return false;
        }
        const auto selector = ReadPrescaler();
        if (selector < 0) { FaultMask |= SdkError; return false; }
        if (selector != 2) { FaultMask |= WrongPrescaler; return false; }
        Armed = true;
        return true;
    }
    bool ReadMicroseconds(std::uint64_t& microseconds) {
        if (!Armed) { FaultMask |= NotArmed; return false; }
        if (FaultMask) return false;
        const auto ticks = ReadRaw();
        if (HaveRead && ticks < LastRawValue) {
            FaultMask |= Regression;
            return false;
        }
        LastRawValue = ticks;
        HaveRead = true;
        microseconds = ToMicroseconds(ticks);
        return true;
    }
    // PS2SDK returns bus cycles, not microseconds. Both products are bounded for every uint64 input.
    static constexpr std::uint64_t ToMicroseconds(std::uint64_t ticks) {
        constexpr std::uint64_t rate = 147456000u;
        constexpr std::uint64_t scale = 1000000u;
        return (ticks / rate) * scale + ((ticks % rate) * scale) / rate;
    }
    std::uint32_t Faults() const { return FaultMask; }
    std::uint64_t LastRawTicks() const { return LastRawValue; }
private:
    RawReader ReadRaw;
    PrescalerReader ReadPrescaler;
    std::uint64_t LastRawValue = 0;
    std::uint32_t FaultMask = 0;
    bool Armed = false;
    bool HaveRead = false;
};
}
