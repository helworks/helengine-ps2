#pragma once
#include <cstdint>
namespace helengine::ps2 {
// Scene/camera state only. The recorder independently requires current-frame real 3D submission.
struct Ps2BenchmarkReadyState {
    bool WantedScene,TransitionActive,PendingOperations;
    std::uint32_t LoadedSceneCount,ActiveScreenCameraCount;
    bool Ready()const{return WantedScene&&!TransitionActive&&!PendingOperations&&LoadedSceneCount==1&&ActiveScreenCameraCount!=0;}
};
}
