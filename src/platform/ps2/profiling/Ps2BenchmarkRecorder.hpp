#pragma once
#include <cstddef>
#include <cstdint>
#ifndef HE_PS2_BENCHMARK_BASELINE
#define HE_PS2_BENCHMARK_BASELINE 0
#endif
#ifndef HE_PS2_BENCHMARK_TRACE
#define HE_PS2_BENCHMARK_TRACE 0
#endif
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
#include "helcpp_config.hpp"
#endif
namespace helengine::ps2 {
struct Ps2BenchmarkConfig { const char* Scene; const char* SceneGuid; const char* CaptureId; std::uint32_t WarmupFrames,RequestedFrames,Iteration; };
struct Ps2BenchmarkEndpoints {
    std::uint64_t UpdateStart,UpdateEnd,PreDrawStart,PreDrawEnd,Draw3DStart,Draw3DEnd;
    std::uint64_t VifStart,VifEnd,GifStart,GifEnd,Draw2DStart,Draw2DEnd,SubmitStart,SubmitEnd;
};
struct Ps2BenchmarkSubmission { std::uint64_t FrameId;std::uintptr_t Core;std::uint32_t Triangles,NonHud2D;bool Draw3DReturned,Draw2DReturned; };
struct Ps2BenchmarkSpan { std::uint64_t Start,End;std::uint32_t Id,Parent,Kind,Code,TypeHash,Owner;std::int32_t Index; };
struct Ps2BenchmarkMetric { std::uint64_t Elapsed=0;std::uint32_t Calls=0; };
struct Ps2BenchmarkFrame {
    std::uint64_t Id=0,Start=0,End=0,SubmissionConfirm=0;
    Ps2BenchmarkEndpoints Phases{};
    std::uintptr_t Core=0;
    std::uint32_t BufferBefore=0,BufferAfter=0,Triangles=0,NonHud2D=0;
};
struct Ps2BenchmarkTraceStore { Ps2BenchmarkSpan Spans[3][256]{};Ps2BenchmarkMetric Metrics[3][11]{};std::uint32_t Count[3]{}; };
template<bool Detailed>struct Ps2BenchmarkStorage {};
template<>struct Ps2BenchmarkStorage<true>:Ps2BenchmarkTraceStore {};
inline bool Ps2BenchmarkTokenEqual(const char* a,const char* b){if(a==nullptr||b==nullptr)return a==b;while(*a&&*a==*b){++a;++b;}return *a==*b;}
class Ps2BenchmarkJsonLine final {
public:
    void Begin(const char* type) { Length=0; Good=true; Text("HE_PS2_BENCH_V1 {\"type\":"); Quoted(type); }
    void String(const char* key, const char* value) { Field(key); Quoted(value); }
    void Number(const char* key, std::uint64_t value) { Field(key); Unsigned(value); }
    void Time(const char* key, std::uint64_t value) { Field(key); Character('"'); Unsigned(value); Character('"'); }
    void Signed(const char* key, std::int32_t value) {
        Field(key);
        if(value<0) { Character('-'); Unsigned(static_cast<std::uint64_t>(-static_cast<std::int64_t>(value))); }
        else Unsigned(static_cast<std::uint64_t>(value));
    }
    void Clock() { Text(",\"clock\":{\"domain\":\"guest\",\"source\":\"PS2SDK GetTimerSystemTime\",\"kind\":\"wall\",\"representation\":\"integer_microseconds\",\"resolution_ns\":2000,\"raw_bus_rate_hz\":147456000,\"raw_prescaler_selector\":2,\"raw_prescaler\":256,\"raw_quantum_ns_numerator\":15625,\"raw_quantum_ns_denominator\":9}"); }
    void Null(const char* key) { Field(key); Text("null"); }
    void Boolean(const char* key, bool value) { Field(key); Text(value?"true":"false"); }
    bool Emit(bool (*line)(void*,const char*), void* context) { Character('}'); return Good && line(context,Buffer); }
private:
    void Character(char value) {
        if(Length+1>=sizeof(Buffer)) { Good=false; return; }
        Buffer[Length++]=value; Buffer[Length]='\0';
    }
    void Text(const char* value) { while(*value) Character(*value++); }
    void Quoted(const char* value) {
        Character('"');
        while(*value) {
            const auto c=static_cast<unsigned char>(*value++);
            if(c<32u || c>=127u) { Good=false; return; }
            if(c=='"' || c=='\\') Character('\\');
            Character(static_cast<char>(c));
        }
        Character('"');
    }
    void Field(const char* key) { Character(','); Quoted(key); Character(':'); }
    void Unsigned(std::uint64_t value) {
        char digits[24]; unsigned count=0;
        do { digits[count++]=static_cast<char>('0'+value%10u); value/=10u; } while(value);
        while(count) Character(digits[--count]);
    }
    char Buffer[2048]{};
    std::size_t Length=0;
    bool Good=true;
};

// Template physically omits all detailed storage from the baseline executable.
template<bool Detailed> class Ps2BenchmarkRecorder final {
public:
    static constexpr std::uint32_t MaxFrames=Detailed?3:30, MaxSpans=Detailed?256:0;
    enum Fault:std::uint32_t {Overflow=1,Clock=2,Incomplete=4,SceneChanged=8,Ordering=16,Configuration=32};
    enum Kind:std::uint32_t {Frame=0,Update,Boundary,Draw,VifWait,GifWait,Draw2D,SubmitFinish,CoreStage,Updateable,CommandStage};
    using EmitLine=bool(*)(void*,const char*);
    explicit Ps2BenchmarkRecorder(Ps2BenchmarkConfig config):Config(config){
        if(!Token(config.Scene)||!Token(config.SceneGuid)||!Token(config.CaptureId)||config.WarmupFrames>30
           ||config.RequestedFrames==0||config.RequestedFrames>MaxFrames)Fail(Configuration);
    }
    bool IsDone()const{return Finished;}
    bool WasExported()const{return Exported;}
    bool IsRecordingFrame()const{return Pending&&!Finished;}
    bool IsMeasuring()const{return IsRecordingFrame()&&Measured;}
    bool NeedsGuardConfirmation()const{return GuardPending;}
    std::uint32_t Faults()const{return FaultMask;}
    std::uint32_t FrameCount()const{return Captured;}
    std::uint64_t PendingFrameId()const{return Current.Id;}
    const Ps2BenchmarkFrame& GetFrame(std::uint32_t i)const{return Frames[i];}
    std::uint32_t SpanCount(std::uint32_t i)const{if constexpr(Detailed)return Trace.Count[i];return 0;}
    const Ps2BenchmarkSpan* Spans(std::uint32_t i)const{if constexpr(Detailed)return Trace.Spans[i];return nullptr;}
    void ClockFault(){Fail(Clock);}
    void AbortFrame(){if(!Exported)Fail(Incomplete);}
    // Preserve diagnostic output, but never qualify a measured frame contaminated by its I/O.
    void DiagnosticIo(){if(IsMeasuring())Fail(Incomplete);}
    void Begin(std::uint64_t id,bool ready,std::uint64_t start,std::uintptr_t core,std::uint32_t buffer){
        if(Finished)return;
        if(Pending||GuardPending){Fail(Incomplete);return;}
        Skipped=false;
        if(!ready){if(Captured||Warmed)Fail(SceneChanged);Skipped=true;return;}
        if(core==0||buffer>1){Fail(Incomplete);return;}
        if(HavePrevious&&(id<=PreviousId||start<PreviousConfirm)){Fail(Ordering);return;}
        if(Attempted==UINT32_MAX){Fail(Overflow);return;}++Attempted;
        Current={};Current.Id=id;Current.Start=start;Current.Core=core;Current.BufferBefore=buffer;
        LastSample=start;HaveRead=false;Pending=true;Measured=Warmed>=Config.WarmupFrames;
        if constexpr(Detailed){Trace.Count[Captured]=0;for(auto& m:Trace.Metrics[Captured])m={};}
    }
    void Read(std::uint64_t now){
        if(!Pending||Finished)return;
        if(now<LastSample){Fail(Clock);return;}LastSample=now;LastRead=now;HaveRead=true;
    }
    void RecordCore(std::uint32_t code,std::uint64_t elapsed){
        if(!Pending||Finished)return;
        if constexpr(Detailed){
            if(code<1||code>17){Fail(Configuration);return;}
            std::uint64_t start=0,end=0;if(!Consume(elapsed,start,end))return;
            AddSpan(start,end,code<10?CoreStage:CommandStage,code,code<=7?2:code<=9?4:7,0,0,-1);
        }
    }
    void RecordComponent(std::int32_t index,std::uint32_t hash,std::uint32_t owner,std::uint64_t elapsed){
        if(!Pending||Finished)return;
        if constexpr(Detailed){std::uint64_t start=0,end=0;if(!Consume(elapsed,start,end))return;AddSpan(start,end,Updateable,0,UINT32_MAX,hash,owner,index);}
    }
    void RecordNative(std::uint32_t code,std::uint64_t elapsed){
        if(!Pending||Finished)return;
        if constexpr(Detailed){
            if(code<100||code>110){Fail(Configuration);return;}auto& m=Trace.Metrics[Captured][code-100];
            if(m.Elapsed>UINT64_MAX-elapsed||m.Calls==UINT32_MAX){Fail(Overflow);return;}m.Elapsed+=elapsed;++m.Calls;
        }
    }
    void End(bool ready,std::uint64_t end,const Ps2BenchmarkEndpoints& phases,const Ps2BenchmarkSubmission& submitted){
        if(Finished||Skipped)return;
        if(!Pending){Fail(Incomplete);return;}
        if(!ready){Fail(SceneChanged);return;}
        if(submitted.FrameId!=Current.Id||submitted.Core!=Current.Core||!submitted.Draw3DReturned
           ||!submitted.Draw2DReturned||submitted.Triangles==0){Fail(Incomplete);return;}
        if(end<Current.Start||end<LastSample){Fail(Clock);return;}
        const std::uint64_t points[]={Current.Start,phases.UpdateStart,phases.UpdateEnd,phases.PreDrawStart,phases.PreDrawEnd,
          phases.Draw3DStart,phases.Draw3DEnd,phases.VifStart,phases.VifEnd,phases.GifStart,phases.GifEnd,
          phases.Draw2DStart,phases.Draw2DEnd,phases.SubmitStart,phases.SubmitEnd,end};
        for(unsigned n=1;n<16;++n)if(points[n]<points[n-1]){Fail(Ordering);return;}
        Current.End=end;Current.Phases=phases;Current.Triangles=submitted.Triangles;Current.NonHud2D=submitted.NonHud2D;
        if constexpr(Detailed){
            AddSpan(Current.Start,end,Frame,0,0,0,0,-1,1);
            AddSpan(phases.UpdateStart,phases.UpdateEnd,Update,0,1,0,0,-1,2);
            AddSpan(phases.PreDrawStart,phases.PreDrawEnd,Boundary,0,1,0,0,-1,3);
            AddSpan(phases.Draw3DStart,phases.Draw3DEnd,Draw,0,1,0,0,-1,4);
            AddSpan(phases.VifStart,phases.VifEnd,VifWait,0,1,0,0,-1,5);
            AddSpan(phases.GifStart,phases.GifEnd,GifWait,0,1,0,0,-1,6);
            AddSpan(phases.Draw2DStart,phases.Draw2DEnd,Draw2D,0,1,0,0,-1,7);
            AddSpan(phases.SubmitStart,phases.SubmitEnd,SubmitFinish,0,1,0,0,-1,8);
            if(Finished||!ValidateSpans())return;
        }
        if(Measured)Frames[Captured++]=Current;
        Pending=false;GuardPending=true;SubmissionReturned=false;
    }
    void MarkSubmissionReturned(std::uint64_t id,std::uintptr_t core,std::uint32_t buffer){
        if(Finished||Skipped)return;
        if(!GuardPending||SubmissionReturned||id!=Current.Id||core!=Current.Core||buffer!=(Current.BufferBefore^1u)){
            Fail(Incomplete);return;
        }
        Current.BufferAfter=buffer;SubmissionReturned=true;
    }
    void ConfirmSubmission(bool ready,std::uint64_t id,std::uintptr_t core,std::uint32_t buffer,std::uint64_t now){
        if(Finished)return;
        if(Skipped){Skipped=false;return;}
        if(Pending||!GuardPending||!SubmissionReturned||id!=Current.Id||core!=Current.Core||buffer!=Current.BufferAfter){Fail(Incomplete);return;}
        if(!ready){Fail(SceneChanged);return;}
        if(now<Current.End||now<LastSample){Fail(Clock);return;}
        if(Measured){Frames[Captured-1].SubmissionConfirm=now;Frames[Captured-1].BufferAfter=buffer;}
        else ++Warmed;
        PreviousId=Current.Id;PreviousConfirm=now;HavePrevious=true;GuardPending=false;SubmissionReturned=false;
        if(Captured==Config.RequestedFrames)Finished=true;
    }
    bool Emit(EmitLine line,void* context){
        if(!Finished||Pending||GuardPending||Exported||line==nullptr)return false;Exported=true;
        Ps2BenchmarkJsonLine out;out.Begin("meta");out.Number("version",1);out.String("platform","ps2");
        out.String("mode",Detailed?"trace":"baseline");out.String("scene",Safe(Config.Scene));out.String("scene_guid",Safe(Config.SceneGuid));out.String("capture_id",Safe(Config.CaptureId));
        out.Number("iteration",Config.Iteration);out.Clock();out.Number("warmup_app_frames",Config.WarmupFrames);out.Number("requested_app_frames",Config.RequestedFrames);
        out.Null("physical_ram_bytes");out.Number("configured_ram_bytes",33554432);out.Number("span_capacity_per_frame",MaxSpans);out.Number("frame_capacity",MaxFrames);
        out.Time("timestamp_origin_us",Captured?Frames[0].Start:0);out.String("submission_guard_boundary","after_finish_display_submission_next_entryguard");
        out.String("presentation_policy","submission_calls_returned_no_vblank_or_gpu_time_claim");out.String("diagnostic_io","renderer_informational_file_io_suppressed_other_io_faults_window");if(!out.Emit(line,context))return false;
        std::uint32_t spans=0,metrics=0;
        if(!FaultMask)for(std::uint32_t f=0;f<Captured;++f){
            const auto& row=Frames[f];out.Begin("frame");out.Time("frame_id",row.Id);out.Number("sample",f);out.Time("start_us",row.Start);out.Time("end_us",row.End);
            out.Time("update_start_us",row.Phases.UpdateStart);out.Time("update_end_us",row.Phases.UpdateEnd);out.Time("pre_draw_start_us",row.Phases.PreDrawStart);out.Time("pre_draw_end_us",row.Phases.PreDrawEnd);
            out.Time("draw3d_start_us",row.Phases.Draw3DStart);out.Time("draw3d_end_us",row.Phases.Draw3DEnd);out.Time("vif_wait_start_us",row.Phases.VifStart);out.Time("vif_wait_end_us",row.Phases.VifEnd);
            out.Time("gif_wait_start_us",row.Phases.GifStart);out.Time("gif_wait_end_us",row.Phases.GifEnd);out.Time("draw2d_start_us",row.Phases.Draw2DStart);out.Time("draw2d_end_us",row.Phases.Draw2DEnd);
            out.Time("submit_start_us",row.Phases.SubmitStart);out.Time("submit_end_us",row.Phases.SubmitEnd);out.Time("submission_confirm_us",row.SubmissionConfirm);
            out.Number("active_buffer_before",row.BufferBefore);out.Number("active_buffer_after",row.BufferAfter);out.Number("scene_submitted_triangles",row.Triangles);out.Number("scene_non_hud_2d_primitives",row.NonHud2D);
            if(!out.Emit(line,context))return false;
            if constexpr(Detailed){
                const char* kinds[]={"frame","update","boundary","draw","vif_wait","gif_wait","draw2d","submit_finish","core_stage","updateable","command_stage"};
                for(std::uint32_t s=0;s<Trace.Count[f];++s){const auto& e=Trace.Spans[f][s];out.Begin("span");out.Time("frame_id",row.Id);out.Number("id",e.Id);out.Number("parent_id",e.Parent);out.String("kind",kinds[e.Kind]);out.Number("code",e.Code);out.Time("start_us",e.Start);out.Time("end_us",e.End);out.Signed("index",e.Index);out.Number("type_hash",e.TypeHash);out.Number("owner",e.Owner);if(!out.Emit(line,context))return false;++spans;}
                for(unsigned n=0;n<11;++n)if(Trace.Metrics[f][n].Calls){const auto& m=Trace.Metrics[f][n];out.Begin("metric");out.Time("frame_id",row.Id);out.Number("id",100+n);out.Time("elapsed_us",m.Elapsed);out.Number("calls",m.Calls);if(!out.Emit(line,context))return false;++metrics;}
            }
        }
        out.Begin("end");out.Boolean("complete",FaultMask==0);out.Number("faults",FaultMask);out.Number("frames",FaultMask?0:Captured);out.Number("spans",spans);out.Number("metrics",metrics);out.Number("attempted_frames",Attempted);return out.Emit(line,context);
    }
private:
    static bool Token(const char* s){if(!s||!*s)return false;for(unsigned n=0;;++n){const char c=s[n];if(!c)return n<=80;if(n>=80||!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))return false;}}
    static const char* Safe(const char* s){return Token(s)?s:"invalid";}
    void Fail(std::uint32_t fault){FaultMask|=fault;Finished=true;Pending=false;GuardPending=false;}
    bool Consume(std::uint64_t elapsed,std::uint64_t& start,std::uint64_t& end){if(!HaveRead||elapsed>LastRead||LastRead-elapsed<Current.Start){Fail(Clock);return false;}start=LastRead-elapsed;end=LastRead;HaveRead=false;return true;}
    void AddSpan(std::uint64_t start,std::uint64_t end,std::uint32_t kind,std::uint32_t code,std::uint32_t parent,std::uint32_t hash,std::uint32_t owner,std::int32_t index,std::uint32_t fixed=0){
        if constexpr(Detailed){if(Finished)return;auto& count=Trace.Count[Captured];if(count>=256||(fixed==0&&count>=248)){Fail(Overflow);return;}Trace.Spans[Captured][count]={start,end,fixed?fixed:9+count,parent,kind,code,hash,owner,index};++count;}
    }
    bool ValidateSpans(){
        if constexpr(Detailed){
            auto* events=Trace.Spans[Captured];const auto count=Trace.Count[Captured];bool object=false,boundary=false,render=false;
            for(std::uint32_t n=0;n<count;++n){auto& e=events[n];if(e.Kind==CoreStage&&e.Code==3)object=true;if(e.Kind==CoreStage&&e.Code==8)boundary=true;if(e.Kind==CoreStage&&e.Code==9)render=true;
                if(e.Parent==UINT32_MAX){const Ps2BenchmarkSpan* best=nullptr;for(std::uint32_t p=0;p<count;++p){const auto& candidate=events[p];if(candidate.Kind==CoreStage&&candidate.Code==3&&candidate.Start<=e.Start&&e.End<=candidate.End&&(!best||candidate.End-candidate.Start<best->End-best->Start))best=&candidate;}if(!best){Fail(Incomplete);return false;}e.Parent=best->Id;}
                if(e.End<e.Start||e.Start<Current.Start||e.End>Current.End){Fail(Ordering);return false;}
                if(e.Parent){const Ps2BenchmarkSpan* parent=nullptr;for(std::uint32_t p=0;p<count;++p)if(events[p].Id==e.Parent){parent=&events[p];break;}if(!parent||parent->Start>e.Start||e.End>parent->End){Fail(Ordering);return false;}}
                for(std::uint32_t p=0;p<n;++p)if(events[p].Id==e.Id){Fail(Ordering);return false;}
            }
            if(!object||!boundary||!render){Fail(Incomplete);return false;}
        }
        return true;
    }
    Ps2BenchmarkConfig Config;
    Ps2BenchmarkFrame Frames[MaxFrames]{};
    Ps2BenchmarkStorage<Detailed> Trace{};
    Ps2BenchmarkFrame Current{};
    std::uint64_t LastRead=0,LastSample=0,PreviousId=0,PreviousConfirm=0;
    std::uint32_t Captured=0,Warmed=0,Attempted=0,FaultMask=0;
    bool Pending=false,Measured=false,Finished=false,Exported=false,HaveRead=false,HavePrevious=false,Skipped=false,GuardPending=false,SubmissionReturned=false;
};
#if (HE_PS2_BENCHMARK_BASELINE!=0 && HE_PS2_BENCHMARK_BASELINE!=1) || (HE_PS2_BENCHMARK_TRACE!=0 && HE_PS2_BENCHMARK_TRACE!=1)
#error PS2 benchmark modes must be 0 or 1
#endif
#if (HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE) && defined(HE_PS2_MENU_BENCHMARK) && HE_PS2_MENU_BENCHMARK
#error PS2 benchmark requires legacy aggregate instrumentation disabled
#endif
#if HE_PS2_BENCHMARK_BASELINE && HE_PS2_BENCHMARK_TRACE
#error Select one PS2 benchmark mode
#endif
#if HE_PS2_BENCHMARK_BASELINE && (!defined(HE_CPP_FEATURE_RUNTIME_PROFILER) || HE_CPP_FEATURE_RUNTIME_PROFILER)
#error PS2 baseline requires actual generated profiler feature0
#endif
#if HE_PS2_BENCHMARK_TRACE && (!defined(HE_CPP_FEATURE_RUNTIME_PROFILER) || !HE_CPP_FEATURE_RUNTIME_PROFILER)
#error PS2 trace requires actual generated profiler feature1
#endif
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
#if !defined(HE_PS2_BENCHMARK_SCENE) || !defined(HE_PS2_BENCHMARK_SCENE_GUID) || !defined(HE_PS2_BENCHMARK_CAPTURE_ID) || !defined(HE_PS2_BENCHMARK_WARMUP_FRAMES) || !defined(HE_PS2_BENCHMARK_MEASURED_FRAMES) || !defined(HE_PS2_BENCHMARK_ITERATION)
#error PS2 benchmark metadata must be explicit
#endif
using Ps2ActiveBenchmark=Ps2BenchmarkRecorder<HE_PS2_BENCHMARK_TRACE!=0>;
inline Ps2ActiveBenchmark& ActivePs2Benchmark(){static Ps2ActiveBenchmark recorder({HE_PS2_BENCHMARK_SCENE,HE_PS2_BENCHMARK_SCENE_GUID,HE_PS2_BENCHMARK_CAPTURE_ID,HE_PS2_BENCHMARK_WARMUP_FRAMES,HE_PS2_BENCHMARK_MEASURED_FRAMES,HE_PS2_BENCHMARK_ITERATION});return recorder;}
#endif
}
