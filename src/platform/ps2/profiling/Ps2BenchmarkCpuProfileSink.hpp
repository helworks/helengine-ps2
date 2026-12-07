#pragma once
#include "platform/ps2/profiling/Ps2BenchmarkRecorder.hpp"
#include "platform/ps2/profiling/Ps2BenchmarkClock.hpp"
#if HE_PS2_BENCHMARK_TRACE
#include "IRuntimeCpuProfileSink.hpp"
namespace helengine::ps2 {
// Borrows the same bounded recorder/clock as the host frame; never owns Core or updateables.
class Ps2BenchmarkCpuProfileSink final : public ::IRuntimeCpuProfileSink {
public:
    Ps2BenchmarkCpuProfileSink(Ps2BenchmarkRecorder<true>& recorder,Ps2BenchmarkClock& clock)
        : Recorder(recorder),Clock(clock) {}
    void ClockFault() override;
    std::uint64_t ReadMicroseconds() override;
    void RecordStage(::RuntimeCpuProfileStage stage,std::uint64_t elapsedMicroseconds) override;
    void RecordUpdateable(::IUpdateable* item,std::int32_t index,std::uint32_t typeHash,
        std::uint32_t ownerSceneEntityId,std::uint64_t elapsedMicroseconds) override;
    void RegisterType(::IUpdateable* item,std::uint32_t typeHash,HeCppString typeName) override;
private:
    Ps2BenchmarkRecorder<true>& Recorder;
    Ps2BenchmarkClock& Clock;
};
}
#endif
