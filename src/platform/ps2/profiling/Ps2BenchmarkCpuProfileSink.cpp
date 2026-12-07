#include "platform/ps2/profiling/Ps2BenchmarkCpuProfileSink.hpp"
#if HE_PS2_BENCHMARK_TRACE
namespace helengine::ps2 {
void Ps2BenchmarkCpuProfileSink::ClockFault(){Recorder.ClockFault();}
std::uint64_t Ps2BenchmarkCpuProfileSink::ReadMicroseconds(){
    std::uint64_t now=0;
    if(!Clock.ReadMicroseconds(now)){Recorder.ClockFault();return 0;}
    Recorder.Read(now);
    return now;
}
void Ps2BenchmarkCpuProfileSink::RecordStage(::RuntimeCpuProfileStage stage,std::uint64_t elapsed){
    Recorder.RecordCore(static_cast<std::uint32_t>(stage),elapsed);
}
void Ps2BenchmarkCpuProfileSink::RecordUpdateable(::IUpdateable*,std::int32_t index,std::uint32_t hash,std::uint32_t owner,std::uint64_t elapsed){
    Recorder.RecordComponent(index,hash,owner,elapsed);
}
void Ps2BenchmarkCpuProfileSink::RegisterType(::IUpdateable*,std::uint32_t,HeCppString){
    // Type hashes remain literal labels; no dictionary allocation occurs in timed callbacks.
}
}
#endif
