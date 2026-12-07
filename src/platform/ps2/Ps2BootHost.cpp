#include "Batch2DGeometry.hpp"
#include "SpriteQuad2D.hpp"
#include "platform/ps2/Ps2BootHost.hpp"

#include <dma.h>
#include <dmaKit.h>
#include <debug.h>
#include <fcntl.h>
#include <libcdvd.h>
#include <malloc.h>
#include <packet2.h>
#include <packet2_utils.h>
#include <gsKit.h>
#include <gsInline.h>
#include <cerrno>
#include <algorithm>
#include <ctime>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <cmath>
#include <cstdint>
#include <exception>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <unistd.h>
#include <vector>

#include "Asset.hpp"
#include "BinaryReaderLE.hpp"
#include "helcpp_config.hpp"
#include "Core.hpp"
#include "CoreInitializationOptions.hpp"
#include "ContentManager.hpp"
#include "platform/ps2/Ps2DiscContentStreamSource.hpp"
#include "CameraComponent.hpp"
#include "Entity.hpp"
#include "FPSComponent.hpp"
#include "FontAsset.hpp"
#include "FontChar.hpp"
#include "FontInfo.hpp"
#include "ICamera.hpp"
#include "IDrawable3D.hpp"
#include "IAudioBackend.hpp"
#include "IRuntimeDiagnosticsProvider.hpp"
#include "IRuntimeEntityDisposalDiagnosticsProvider.hpp"
#if HE_CPP_REQ_DEBUG
#if __has_include("IRuntimeSceneLoadTimingDiagnosticsProvider.hpp")
#define HE_PS2_HAS_SCENE_LOAD_TIMING_DIAGNOSTICS_INTERFACE 1
#include "IRuntimeSceneLoadTimingDiagnosticsProvider.hpp"
#else
#define HE_PS2_HAS_SCENE_LOAD_TIMING_DIAGNOSTICS_INTERFACE 0
#endif
#else
#define HE_PS2_HAS_SCENE_LOAD_TIMING_DIAGNOSTICS_INTERFACE 0
#endif
#include "IRuntimeSceneTransitionDiagnosticsProvider.hpp"
#include "IRuntimeUpdateStageDiagnosticsProvider.hpp"
#include "IRoundedRectDrawable2D.hpp"
#include "ISpriteDrawable2D.hpp"
#include "ITextDrawable2D.hpp"
#include "ModelAsset.hpp"
#include "ObjectManager.hpp"
#include "PlatformInfo.hpp"
#include "RenderCommand2DType.hpp"
#include "RenderCommandList2D.hpp"
#include "RenderCommandListBuilder2D.hpp"
#if HE_PS2_MENU_BENCHMARK
#include "platform/ps2/Ps2RenderCommandCpuProfileSink.hpp"
#include "platform/ps2/Ps2PlaybackCpuProfile.hpp"
#endif
#include "SceneAsset.hpp"
#include "SceneComponentAssetRecord.hpp"
#include "SceneEntityAsset.hpp"
#include "SceneManager.hpp"
#include "SpriteComponent.hpp"
#include "platform/ps2/audio/Ps2AudioBackend.hpp"
#include "platform/ps2/Ps2InputBackend.hpp"
#include "platform/ps2/Ps2SceneStartup.hpp"
#include "platform/ps2/rendering/Ps2RenderManager3D.hpp"
#include "platform/ps2/rendering/Ps2TexturedQuadPrimitive.hpp"
#include "platform/ps2/Ps2TexturedQuadMath.hpp"
#include "platform/ps2/Ps2GlyphBatch.hpp"
#include "platform/ps2/rendering/Ps2RuntimeMaterial.hpp"
#include "platform/ps2/rendering/vu/Ps2VuMicroProgramAddresses.hpp"
#include "TextureUtils.hpp"
#include "RenderManager2D.hpp"
#include "RenderManager3D.hpp"
#include "StandardPlatformAction.hpp"
#include "StandardPlatformActionBinding.hpp"
#include "StandardPlatformInputConfiguration.hpp"
#include "InputControlId.hpp"
#include "InputControlKind.hpp"
#include "InputDeviceKind.hpp"
#include "InputSystem.hpp"
#include "DebugComponent.hpp"
#include "PointerInteractionSystem.hpp"
#include "IPhysicsRuntime.hpp"
#include "PhysicsFixedStepScheduler.hpp"
#include "runtime/finally.hpp"
#include "runtime/native_list.hpp"
#include "runtime/native_cast.hpp"
#include "runtime/runtime_ps2_asset_path_manifest.hpp"
#include "runtime/runtime_ps2_platform_info.hpp"
#include "runtime/runtime_scene_catalog_manifest.hpp"
#include "runtime/runtime_startup_manifest.hpp"
#include "runtime/runtime_standard_platform_input_manifest.hpp"
#include "runtime/native_exceptions.hpp"
#include "RuntimeModel.hpp"
#include "RuntimeSceneLoadService.hpp"
#include "RuntimeSceneCatalog.hpp"
#include "RuntimeSceneCatalogEntry.hpp"
#include "SceneLoadMode.hpp"
#include "RuntimeTexture.hpp"
#if __has_include("GeneratedRuntimeModuleRegistration.hpp")
#define HE_PS2_HAS_GENERATED_RUNTIME_MODULES 1
#include "GeneratedRuntimeModuleRegistration.hpp"
#else
#define HE_PS2_HAS_GENERATED_RUNTIME_MODULES 0
#endif
#if __has_include("Physics3DRuntimeComponentRegistration.hpp")
#define HE_PS2_HAS_PHYSICS3D_RUNTIME_REGISTRATION 1
#include "Physics3DRuntimeComponentRegistration.hpp"
#else
#define HE_PS2_HAS_PHYSICS3D_RUNTIME_REGISTRATION 0
#endif
#include "Ps2TextureAsset.hpp"
#include "platform/ps2/rendering/Ps2NativeTextureUpload.hpp"
#include "system/io/file.hpp"
#include "system/io/memory-stream.hpp"
#include "system/io/path.hpp"
#include "TextLayoutUtils.hpp"
#include "TextureAsset.hpp"
#include "RuntimeMemoryDiagnosticsSnapshot.hpp"
#include "runtime/runtime_physics3d_scene_feature_manifest.hpp"

extern "C" {
    extern u32 Ps2OpaqueDraw3D_CodeStart __attribute__((section(".vudata")));
    extern u32 Ps2OpaqueDraw3D_CodeEnd __attribute__((section(".vudata")));
    extern u32 Ps2OpaqueTexturedDraw3D_CodeStart __attribute__((section(".vudata")));
    extern u32 Ps2OpaqueTexturedDraw3D_CodeEnd __attribute__((section(".vudata")));
    extern u32 Ps2OpaqueTexturedPretransformedDraw3D_CodeStart __attribute__((section(".vudata")));
    extern u32 Ps2OpaqueTexturedPretransformedDraw3D_CodeEnd __attribute__((section(".vudata")));
}

#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
#include <timer.h>
#include "LoadedSceneRecord.hpp"
#include "platform/ps2/profiling/Ps2BenchmarkRecorder.hpp"
#include "platform/ps2/profiling/Ps2BenchmarkClock.hpp"
#include "platform/ps2/profiling/Ps2BenchmarkReadiness.hpp"
#if HE_PS2_BENCHMARK_TRACE
#include "platform/ps2/profiling/Ps2BenchmarkCpuProfileSink.hpp"
#endif
#endif

namespace {
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
    std::uint64_t BenchmarkAppFrameId=0;
    std::uint64_t BenchmarkReadRawTicks(){return static_cast<std::uint64_t>(::GetTimerSystemTime());}
    std::int32_t BenchmarkReadPrescaler(){return static_cast<std::int32_t>(::GetTimerPreScaleFactor());}
    helengine::ps2::Ps2BenchmarkClock& BenchmarkClock(){
        static helengine::ps2::Ps2BenchmarkClock clock(BenchmarkReadRawTicks,BenchmarkReadPrescaler);
        return clock;
    }
    std::uint64_t BenchmarkReadUs(){
        std::uint64_t now=0;
        if(!BenchmarkClock().ReadMicroseconds(now))helengine::ps2::ActivePs2Benchmark().ClockFault();
        return now;
    }
    bool EmitBenchmarkLine(void*,const char* line){return std::printf("\n%s\n",line)>=0 && std::fflush(stdout)==0;}
#if HE_PS2_BENCHMARK_TRACE
    helengine::ps2::Ps2BenchmarkCpuProfileSink& BenchmarkSink(){
        static helengine::ps2::Ps2BenchmarkCpuProfileSink sink(helengine::ps2::ActivePs2Benchmark(),BenchmarkClock());
        return sink;
    }
#endif
    bool BenchmarkSceneReady(::Core* core){
        if(core==nullptr||core->get_SceneManager()==nullptr||core->get_ObjectManager()==nullptr)return false;
        auto* manager=core->get_SceneManager();auto* loaded=manager->get_LoadedScenes();
        const auto count=loaded==nullptr?0:loaded->get_Count();
        auto* scene=count==1?loaded->get_Item(0):nullptr;
        auto* cameras=core->get_ObjectManager()->get_Cameras();std::uint32_t active=0;
        if(cameras!=nullptr)for(std::int32_t i=0;i<cameras->get_Count();++i){
            // Match Ps2RenderManager3D::GetActiveCamera: selection, not a stronger enabled/target claim.
            auto* camera=he_cpp_try_cast<::CameraComponent>((*cameras)[i]);
            if(camera==nullptr||camera->get_IsDisposed())continue;
            auto* parent=camera->get_ParentUnsafe();
            if(parent==nullptr||parent->get_IsDisposed())continue;
            active=1;break;
        }
        return helengine::ps2::Ps2BenchmarkReadyState{
            scene!=nullptr&&helengine::ps2::Ps2BenchmarkTokenEqual(scene->get_SceneId().c_str(),HE_PS2_BENCHMARK_SCENE_GUID),
            manager->get_IsSceneTransitionActive(),manager->get_HasPendingSceneOperations(),static_cast<std::uint32_t>(count),active}.Ready();
    }
#endif
    enum class UpdatePhaseDiagnosticMode {
        Full,
        SkipAll,
        InputEarlyOnly,
        InputLateOnly,
        InputOnly,
        BackendCaptureOnly,
        AllManual,
        FrameStatsOnly,
        ObjectManagerOnly,
        PhysicsOnly,
        PointerOnly
    };

    constexpr const char* Ps2BootVersionStamp = "PS2CITYBOOT-5";
    constexpr const char* CubeModelDiagnosticPath = "cdrom0:\\COOKED\\ENGINE\\MODELS\\CUBE.HAS;1";
    constexpr const char* CubeMaterialEarlyDiagnosticPath = "cdrom0:\\COOKED\\ENGINE\\MAT\\CUBE00\\CUBE00.HAS;1";
    constexpr const char* CubeMaterialLateDiagnosticPath = "cdrom0:\\COOKED\\ENGINE\\MAT\\CUBE14\\CUBE14.HAS;1";
    constexpr const char* SceneLocalMaterialCookedDiagnosticPath = "cdrom0:\\COOKED\\MAD3CCDB\\REFF7C42\\CO5CB17F\\CUBE14.HEL;1";
    constexpr const char* SceneLocalMaterialRootDiagnosticPath = "cdrom0:\\MAD3CCDB\\REFF7C42\\CO5CB17F\\CUBE14.HEL;1";
    constexpr bool EnableCubeSpriteDiagnostics = false;
    constexpr bool EnableCubeTriangle2dDiagnostics = false;
    constexpr bool EnableCubeTriangle3dDiagnostics = false;
    constexpr bool EnableCubeRuntimeDiagnostics = false;
    constexpr bool EnableDraw2dExecutionDiagnostics = false;
    constexpr bool EnableRoundedRectDrawSkipDiagnostics = false;
    constexpr bool EnableGlyphQuadDrawSkipDiagnostics = false;
    constexpr bool EnableCubeRuntimeDiagnosticImmediateHalt = false;
    constexpr bool EnableCubeRuntimePhaseFrameProbe = false;
    constexpr double CubeRuntimeDiagnosticWatchSeconds = 5.0;
    constexpr const char* CubeRuntimeDiagnosticSceneId = "textured_cube_grid";
    constexpr bool EnableVerboseEntityDisposalDiagnostics = false;
    // Benchmark builds reuse the sampler without producing diagnostic overlay rows.
#ifndef HE_PS2_MENU_BENCHMARK
#define HE_PS2_MENU_BENCHMARK 0
#endif
#if HE_PS2_MENU_BENCHMARK != 0 && HE_PS2_MENU_BENCHMARK != 1
#error HE_PS2_MENU_BENCHMARK must be 0 or 1
#endif
    constexpr bool EnableFrameTimingDiagnostics = HE_PS2_MENU_BENCHMARK != 0;
    constexpr bool EnableVuOutputReadbackOverlayDiagnostics = true;
    constexpr bool EnableFrameTimingDiagnosticHalt = false;
    constexpr bool EnableFirstUpdateStateHalt = false;
    constexpr bool EnablePackagedPhysics3DRegistration = true;
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
    constexpr bool EnablePhysicsWarmupTrace = false;
#else
    constexpr bool EnablePhysicsWarmupTrace = true;
#endif
    constexpr UpdatePhaseDiagnosticMode ActiveUpdatePhaseDiagnosticMode = UpdatePhaseDiagnosticMode::Full;
    constexpr const char* StartupSceneDiagnosticOverrideId = nullptr;
    constexpr bool EnableStartupSceneLoadTimingDiagnostic = true;
    constexpr bool EnableStartupScenePreRenderHalt = false;
    constexpr bool EnableFrameBoundaryHeartbeatDiagnostics = false;
    constexpr const char* BootLogHostFilePath = "host:ps2_bootlog.txt";
    constexpr const char* BootLogHostFallbackFilePath = "host0:ps2_bootlog.txt";
    constexpr int BootLogHistoryMaxEntries = 64;
    constexpr int FrameTimingSampleFrameCount = 60;
#if HE_PS2_MENU_BENCHMARK
    helengine::ps2::Ps2RenderCommandCpuProfileSink FrameTimingCommandProfileSink;
    /// Exclusive CPU playback spans share the existing sixty-frame sampling window.
    helengine::ps2::Ps2PlaybackCpuProfile FrameTimingPlaybackProfile;
    /// Borrows the renderer's one command builder for benchmark accounting without owning extra payloads.
    ::RenderCommandListBuilder2D* FrameTimingCommandListBuilder = nullptr;
    /// Records the platform's configured metadata byte budget for the benchmark window.
    int32_t FrameTimingTextCommandReuseBudgetBytes = 0;
#endif
    constexpr double MemoryDiagnosticsSparseSampleDelaySeconds = 60.0;
    constexpr int MemoryDiagnosticsSparseSampleCount = 4;
    constexpr float CubeSpriteDiagnosticLeft = 211.843231f;
    constexpr float CubeSpriteDiagnosticTop = 115.843239f;
    constexpr float CubeSpriteDiagnosticRight = 428.156738f;
    constexpr float CubeSpriteDiagnosticBottom = 332.156738f;
    constexpr float CubeTriangle2dVertexA0X = 211.843231f;
    constexpr float CubeTriangle2dVertexA0Y = 332.156738f;
    constexpr float CubeTriangle2dVertexA1X = 211.843231f;
    constexpr float CubeTriangle2dVertexA1Y = 115.843239f;
    constexpr float CubeTriangle2dVertexA2X = 428.156738f;
    constexpr float CubeTriangle2dVertexA2Y = 332.156738f;
    constexpr float CubeTriangle2dVertexB0X = 428.156738f;
    constexpr float CubeTriangle2dVertexB0Y = 332.156738f;
    constexpr float CubeTriangle2dVertexB1X = 211.843231f;
    constexpr float CubeTriangle2dVertexB1Y = 115.843239f;
    constexpr float CubeTriangle2dVertexB2X = 428.156738f;
    constexpr float CubeTriangle2dVertexB2Y = 115.843239f;
    constexpr float CubeTriangle3dDiagnosticDepth = 1.0f;
        constexpr const char* FrameTimingOverlayBuildNumber = "B332";
    bool DebugConsoleReady = false;
    bool CubeDiagnosticsShown = false;
    bool CubeRuntimeDiagnosticsCompleted = false;
    bool CubeRuntimeDiagnosticWatchActive = false;
    std::clock_t CubeRuntimeDiagnosticWatchStartTicks = 0;
    std::clock_t MemoryDiagnosticsFirstSampleTicks = 0;
    std::clock_t MemoryDiagnosticsLastSampleTicks = 0;
    int PhysicsWarmupUpdateCount = 0;
    bool CubeFrameBoundaryCheckpointLogged = false;
    bool CubeFrameDrawReturnedLogged = false;
    bool CubeFrameGifWaitBeginLogged = false;
    bool CubeFrameGifWaitEndLogged = false;
    bool LoggedFirst2dCommandTrace = false;
    /// Logs only the first two successful textured sprites, after loading-only shapes have passed.
    uint32_t TexturedSpriteColorAuditCount = 0;
    std::string Pending2dCommandTraceSceneId;
    bool Draw2dExecutionDiagnosticsCompleted = false;
    int32_t ActiveDraw2dDiagnosticCommandIndex = -1;
    double FrameTimingUpdateSeconds = 0.0;
    double FrameTimingDraw3dSeconds = 0.0;
    double FrameTimingGifWaitSeconds = 0.0;
    double FrameTimingDraw2dSeconds = 0.0;
    double FrameTimingDraw2dCommandBuildMilliseconds = 0.0;
    double FrameTimingDraw2dCommandPlaybackMilliseconds = 0.0;
    double FrameTimingDrawSeconds = 0.0;
    double FrameTimingPresentSeconds = 0.0;
    double FrameTimingPhysicsMilliseconds = 0.0;
    double FrameTimingProxySyncMilliseconds = 0.0;
    double FrameTimingFramePlanMilliseconds = 0.0;
    double FrameTimingVuBatchBuildMilliseconds = 0.0;
    double FrameTimingVuBatchDispatchCount = 0.0;
    double FrameTimingFastTexturedSourceTriangleCount = 0.0;
    double FrameTimingClippedTexturedSourceTriangleCount = 0.0;
    double FrameTimingRejectedTexturedSourceTriangleCount = 0.0;
    double FrameTimingGeneratedClippedTexturedTriangleCount = 0.0;
    double FrameTimingClippedTexturedBatchCount = 0.0;
    double FrameTimingVuTriangleSetupMilliseconds = 0.0;
    double FrameTimingVuTrianglePrepMilliseconds = 0.0;
    double FrameTimingVuTriangleEmitMilliseconds = 0.0;
    double FrameTimingVuTriangleLightingMilliseconds = 0.0;
    double FrameTimingVuTrianglePayloadFillMilliseconds = 0.0;
    double FrameTimingVuPacketAssemblyMilliseconds = 0.0;
    double FrameTimingTexturedVuStateBuildMilliseconds = 0.0;
    double FrameTimingTexturedVuCommandEncodeMilliseconds = 0.0;
    double FrameTimingVuWaitMilliseconds = 0.0;
    double FrameTimingVuSubmitMilliseconds = 0.0;
    double FrameTimingVuPacketEncodeMilliseconds = 0.0;
    double FrameTimingVifDrainMilliseconds = 0.0;
    double FrameTimingGifDrainMilliseconds = 0.0;
    double FrameTimingLegacyOpaqueMilliseconds = 0.0;
    double FrameTimingLegacyOpaqueTriangleCount = 0.0;
    double FrameTimingSubmittedTriangleCount = 0.0;
    double FrameTimingTexturedSubmittedTriangleCount = 0.0;
    double FrameTimingUntexturedSubmittedTriangleCount = 0.0;
    double FrameTimingTexturedPacketCacheBuildCount = 0.0;
    double FrameTimingFrustumRejectedBatchCount = 0.0;
    double FrameTimingFrustumRejectedSliceCount = 0.0;
    double FrameTimingVifPacketByteCount = 0.0;
    double FrameTimingCompatibleUntexturedGroupCount = 0.0;
    double LastRender2dCommandBuildMilliseconds = 0.0;
    double LastRender2dCommandPlaybackMilliseconds = 0.0;
    int FrameTimingFrameCount = 0;
    bool FrameTimingSampleCompleted = false;
    bool FrameTimingOverlayPending = false;
    bool FrameTimingOverlayPresented = false;
    bool MemoryDiagnosticsFirstSampleCaptured = false;
    int MemoryDiagnosticsCapturedSampleCount = 0;
    // Temporary leak-hunt diagnostic: brackets every updateable's Update() with heap probes via the
    // core's per-updateable stage reports and accumulates surviving bytes per component type hash.
    constexpr bool EnableUpdateableHeapProbeDiagnostics = false;
    // Temporary crash-trace diagnostic: logs every per-updateable stage report so the boot log's
    // final Before line names the component whose Update() raised the frame exception.
    constexpr bool EnableUpdateableCrashTraceDiagnostics = false;
    constexpr int UpdateableHeapProbeTableCapacity = 32;
    constexpr int UpdateableHeapProbeDumpAfterEventCount = 3600;
    long UpdateableHeapProbeBeforeBytes = 0;
    std::uint32_t UpdateableHeapProbeEntryHashes[UpdateableHeapProbeTableCapacity] = {};
    long long UpdateableHeapProbeEntrySumBytes[UpdateableHeapProbeTableCapacity] = {};
    long UpdateableHeapProbeEntryCounts[UpdateableHeapProbeTableCapacity] = {};
    int UpdateableHeapProbeEntryCount = 0;
    int UpdateableHeapProbeEventCount = 0;
    // Temporary leak-hunt diagnostic: brackets every frame phase with heap probes and logs which
    // phase's allocations survive, isolating the main-menu per-frame leak.
    constexpr bool EnableFrameHeapPhaseDiagnostics = false;
    constexpr int FrameHeapPhaseSampleFrameCount = 300;
    long FrameHeapPhaseUpdateBytes = 0;
    long FrameHeapPhaseDraw3dBytes = 0;
    long FrameHeapPhaseDraw2dBytes = 0;
    long FrameHeapPhasePresentBytes = 0;
    long FrameHeapPhaseBetweenFramesBytes = 0;
    int FrameHeapPhaseFrameCount = 0;
    long FrameHeapPhasePreviousFrameEndHeapBytes = -1;
    bool FirstFramePresentCheckpointLogged = false;
    std::string FrameTimingOverlayLine1;
    std::string FrameTimingOverlayLine2;
    std::string FrameTimingOverlayDetailLine;
    std::string FrameTimingOverlayAdditionalText;
    std::vector<std::string> BootLogHistory;
    bool BootLogHostFileStatusPrinted = false;
    GSGLOBAL* ActiveGsGlobal = nullptr;
    double CookedTextureOpenMilliseconds = 0.0;
    double CookedTextureBufferedReadMilliseconds = 0.0;
    double CookedTextureDeserializeMilliseconds = 0.0;
    double CookedTexturePopulateMilliseconds = 0.0;
    double CookedTextureRuntimeTextureCreateMilliseconds = 0.0;
    constexpr uint8_t Ps2BinaryEndiannessLittleEndian = 1;
    constexpr uint8_t Ps2BinaryHeaderCurrentVersion = 2;
    constexpr uint8_t Ps2BinaryHeaderLegacyVersion = 1;
    constexpr uint16_t Ps2BinaryHeaderFormatId = 2;
    constexpr uint16_t Ps2BinaryRecordKindAsset = 1;
    constexpr uint16_t Ps2BinaryValueKindTextureAsset = 2;
    constexpr uint8_t Ps2BinaryRuntimeAssetIdentityVersion = 1;
    constexpr uint8_t Ps2BinaryTextureStorageMetadataVersion = 2;

    const char* ResolveUpdatePhaseDiagnosticModeName(UpdatePhaseDiagnosticMode mode) {
        switch (mode) {
            case UpdatePhaseDiagnosticMode::Full:
                return "full";
            case UpdatePhaseDiagnosticMode::SkipAll:
                return "skip-all";
            case UpdatePhaseDiagnosticMode::InputEarlyOnly:
                return "input-early-only";
            case UpdatePhaseDiagnosticMode::InputLateOnly:
                return "input-late-only";
            case UpdatePhaseDiagnosticMode::InputOnly:
                return "input-only";
            case UpdatePhaseDiagnosticMode::BackendCaptureOnly:
                return "backend-capture-only";
            case UpdatePhaseDiagnosticMode::AllManual:
                return "all-manual";
            case UpdatePhaseDiagnosticMode::FrameStatsOnly:
                return "frame-stats-only";
            case UpdatePhaseDiagnosticMode::ObjectManagerOnly:
                return "object-manager-only";
            case UpdatePhaseDiagnosticMode::PhysicsOnly:
                return "physics-only";
            case UpdatePhaseDiagnosticMode::PointerOnly:
                return "pointer-only";
        }

        return "unknown";
    }

    std::string FormatMillisecondsFromClockTicks(std::clock_t startTicks, std::clock_t endTicks);
    double ResolveMillisecondsFromClockTicks(std::clock_t startTicks, std::clock_t endTicks);
    std::string FormatOverlayMilliseconds(double milliseconds);
    std::string FormatFloat4(const ::float4& value);

    u8 ResolveCameraClearColorComponent(float component, float maximumValue) {
        const double clampedComponent = std::clamp(static_cast<double>(component), 0.0, 1.0);
        return static_cast<u8>(std::clamp(
            std::lround(clampedComponent * static_cast<double>(maximumValue)),
            0l,
            static_cast<long>(maximumValue)));
    }

    u64 ResolveFrameClearColor(::Core* engineCore) {
        constexpr u8 DefaultClearComponent = 0x10;
        constexpr u8 DefaultClearAlpha = 0x00;
        if (engineCore == nullptr || engineCore->get_ObjectManager() == nullptr) {
            return GS_SETREG_RGBAQ(DefaultClearComponent, DefaultClearComponent, DefaultClearComponent, DefaultClearAlpha, 0x00);
        }

        List<::ICamera*>* cameras = engineCore->get_ObjectManager()->get_Cameras();
        if (cameras == nullptr) {
            return GS_SETREG_RGBAQ(DefaultClearComponent, DefaultClearComponent, DefaultClearComponent, DefaultClearAlpha, 0x00);
        }

        for (int32_t cameraIndex = 0; cameraIndex < cameras->get_Count(); cameraIndex++) {
            ::CameraComponent* camera = he_cpp_try_cast<::CameraComponent>((*cameras)[cameraIndex]);
            if (camera == nullptr || camera->get_IsDisposed()) {
                continue;
            }

            ::Entity* cameraParent = camera->get_ParentUnsafe();
            if (cameraParent == nullptr || cameraParent->get_IsDisposed() ||
                !cameraParent->get_IsHierarchyEnabled() || cameraParent->get_IsRenderHierarchySuppressed()) {
                continue;
            }

            ::CameraClearSettings clearSettings = camera->get_ClearSettings();
            if (!clearSettings.get_ClearColorEnabled()) {
                return GS_SETREG_RGBAQ(DefaultClearComponent, DefaultClearComponent, DefaultClearComponent, DefaultClearAlpha, 0x00);
            }

            const ::float4 clearColor = clearSettings.get_ClearColor();
            return GS_SETREG_RGBAQ(
                ResolveCameraClearColorComponent(static_cast<float>(clearColor.X), 255.0f),
                ResolveCameraClearColorComponent(static_cast<float>(clearColor.Y), 255.0f),
                ResolveCameraClearColorComponent(static_cast<float>(clearColor.Z), 255.0f),
                ResolveCameraClearColorComponent(static_cast<float>(clearColor.W), 128.0f),
                0x00);
        }

        return GS_SETREG_RGBAQ(DefaultClearComponent, DefaultClearComponent, DefaultClearComponent, DefaultClearAlpha, 0x00);
    }

    void ApplyPlatformPerformanceOverlayRows(::Core* engineCore);
    void BootLog(const char* message);

    void BootLog(const std::string& message);

    /// <summary>Logs managed diagnostic text through the existing nullable native bridge.</summary>
    void BootLog(const HeCppString& message);

    void HostLogOnly(const char* message);

    void HostLogOnly(const std::string& message);

    void AppendBootLogToHostFile(const char* message);

    void PrintHostLogStatusLine(const std::string& message);

    void TrimBootLogHistory();

    void PresentBootLogHistoryToDebugConsole();

    class Ps2BootRuntimeDiagnosticsProvider final
        : public ::IRuntimeDiagnosticsProvider
        , public ::IRuntimeSceneTransitionDiagnosticsProvider
        , public ::IRuntimeEntityDisposalDiagnosticsProvider
        , public ::IRuntimeUpdateStageDiagnosticsProvider
#if HE_PS2_HAS_SCENE_LOAD_TIMING_DIAGNOSTICS_INTERFACE
        , public ::IRuntimeSceneLoadTimingDiagnosticsProvider
#endif
    {
    public:
        Ps2BootRuntimeDiagnosticsProvider()
            : CurrentLoadSceneId(),
              LastSceneStage(),
              LastSceneStageTicks(0),
              SceneLoadStartTicks(0),
              PhaseTimingsMilliseconds() {
        }

        ::RuntimeMemoryDiagnosticsSnapshot* CaptureSnapshot() override {
            return new ::RuntimeMemoryDiagnosticsSnapshot();
        }

        void ReportEntityDisposalStage(HeCppString stage, int32_t entityChildCount, int32_t componentCount, int32_t componentIndex) override {
            if (!EnableVerboseEntityDisposalDiagnostics) {
                return;
            }

            if (!String::StartsWith(stage, "Before", StringComparison::Ordinal) &&
                !String::StartsWith(stage, "After", StringComparison::Ordinal)) {
                return;
            }

            BootLog(
                std::string("entity disposal stage=")
                + stage
                + " childCount="
                + std::to_string(entityChildCount)
                + " componentCount="
                + std::to_string(componentCount)
                + " componentIndex="
                + std::to_string(componentIndex));
        }

        void ReportSceneTransitionStage(HeCppString stage, HeCppString sceneId, int32_t loadedSceneCount, int32_t pendingOperationCount) override {
            const std::clock_t nowTicks = std::clock();
            if (!String::Equals(sceneId, CurrentLoadSceneId, StringComparison::Ordinal)) {
                CurrentLoadSceneId = sceneId;
                LastSceneStage = String::get_Empty();
                LastSceneStageTicks = nowTicks;
                SceneLoadStartTicks = nowTicks;
            }

            const std::string sincePrevious = FormatMillisecondsFromClockTicks(LastSceneStageTicks, nowTicks);
            const std::string sinceStart = FormatMillisecondsFromClockTicks(SceneLoadStartTicks, nowTicks);
            BootLog(
                std::string("scene id=")
                + sceneId
                + " stage="
                + stage
                + " dt="
                + sincePrevious
                + " total="
                + sinceStart
                + " loaded="
                + std::to_string(loadedSceneCount)
                + " pending="
                + std::to_string(pendingOperationCount));
            if (String::Equals(stage, "LoadSceneImmediateEnd", StringComparison::Ordinal)
                && (sceneId.find("colored_cube_grid") != std::string::npos
                    || sceneId.find("textured_cube_grid") != std::string::npos)) {
                Pending2dCommandTraceSceneId = sceneId.raw();
                LoggedFirst2dCommandTrace = false;
            }
            LastSceneStage = stage;
            LastSceneStageTicks = nowTicks;
        }

        void ReportUpdateStage(HeCppString stage) override {
            if (String::StartsWith(stage, "Ownership:", StringComparison::Ordinal)) {
                BootLog(stage);
            }

            if (EnableUpdateableCrashTraceDiagnostics
                && (String::StartsWith(stage, "BeforeObjectManagerUpdateable", StringComparison::Ordinal)
                    || String::StartsWith(stage, "AfterObjectManagerUpdateable", StringComparison::Ordinal))) {
                BootLog(stage);
            }

            if (!EnableUpdateableHeapProbeDiagnostics) {
                return;
            }

            if (String::StartsWith(stage, "BeforeObjectManagerUpdateable", StringComparison::Ordinal)) {
                UpdateableHeapProbeBeforeBytes = static_cast<long>(mallinfo().uordblks);
                return;
            }

            if (!String::StartsWith(stage, "AfterObjectManagerUpdateable", StringComparison::Ordinal)) {
                return;
            }

            const long deltaBytes = static_cast<long>(mallinfo().uordblks) - UpdateableHeapProbeBeforeBytes;
            const std::uint32_t typeHash = ParseUpdateableStageTypeHash(stage.raw());
            AccumulateUpdateableHeapDelta(typeHash, deltaBytes);
        }

        /// <summary>
        /// Extracts the reported stable component type hash from one per-updateable stage label.
        /// </summary>
        /// <param name="stage">Stage label of the form "...Updateable index=N hash=H owner=O".</param>
        /// <returns>The parsed type hash, or zero when the label carries none.</returns>
        static std::uint32_t ParseUpdateableStageTypeHash(const std::string& stage) {
            const std::size_t position = stage.find(" hash=");
            if (position == std::string::npos) {
                return 0u;
            }

            return static_cast<std::uint32_t>(std::strtoul(stage.c_str() + position + 6u, nullptr, 10));
        }

        /// <summary>
        /// Accumulates one surviving-heap delta for a component type hash and periodically logs every entry.
        /// </summary>
        /// <param name="typeHash">Stable component type hash reported by the object manager.</param>
        /// <param name="deltaBytes">Heap bytes surviving the component's Update() call.</param>
        static void AccumulateUpdateableHeapDelta(std::uint32_t typeHash, long deltaBytes) {
            int entryIndex = -1;
            for (int index = 0; index < UpdateableHeapProbeEntryCount; index++) {
                if (UpdateableHeapProbeEntryHashes[index] == typeHash) {
                    entryIndex = index;
                    break;
                }
            }
            if (entryIndex < 0 && UpdateableHeapProbeEntryCount < UpdateableHeapProbeTableCapacity) {
                entryIndex = UpdateableHeapProbeEntryCount;
                UpdateableHeapProbeEntryHashes[entryIndex] = typeHash;
                UpdateableHeapProbeEntryCount += 1;
            }
            if (entryIndex >= 0) {
                UpdateableHeapProbeEntrySumBytes[entryIndex] += deltaBytes;
                UpdateableHeapProbeEntryCounts[entryIndex] += 1;
            }

            UpdateableHeapProbeEventCount += 1;
            if (UpdateableHeapProbeEventCount < UpdateableHeapProbeDumpAfterEventCount) {
                return;
            }

            for (int index = 0; index < UpdateableHeapProbeEntryCount; index++) {
                HostLogOnly(
                    std::string("updateable heap hash=") + std::to_string(UpdateableHeapProbeEntryHashes[index])
                    + " sum=" + std::to_string(UpdateableHeapProbeEntrySumBytes[index])
                    + " count=" + std::to_string(UpdateableHeapProbeEntryCounts[index]));
                UpdateableHeapProbeEntrySumBytes[index] = 0;
                UpdateableHeapProbeEntryCounts[index] = 0;
            }
            UpdateableHeapProbeEventCount = 0;
        }

#if HE_PS2_HAS_SCENE_LOAD_TIMING_DIAGNOSTICS_INTERFACE
        void ReportSceneLoadPhaseTiming(std::string phaseName, double elapsedMilliseconds) override {
            PhaseTimingsMilliseconds[phaseName] = elapsedMilliseconds;
            BootLog(
                std::string("scene timing ")
                + phaseName
                + " ms="
                + std::to_string(elapsedMilliseconds));
        }

        double GetPhaseTimingMilliseconds(const std::string& phaseName) const {
            const std::unordered_map<std::string, double>::const_iterator phaseTiming = PhaseTimingsMilliseconds.find(phaseName);
            if (phaseTiming == PhaseTimingsMilliseconds.end()) {
                return -1.0;
            }

            return phaseTiming->second;
        }
#endif

    private:
        HeCppString CurrentLoadSceneId;
        HeCppString LastSceneStage;
        std::clock_t LastSceneStageTicks;
        std::clock_t SceneLoadStartTicks;
        std::unordered_map<std::string, double> PhaseTimingsMilliseconds;
    };

    void BootLogTimingSummary(Ps2BootRuntimeDiagnosticsProvider* diagnosticsProvider, const char* label, const char* phaseName) {
#if HE_PS2_HAS_SCENE_LOAD_TIMING_DIAGNOSTICS_INTERFACE
        if (diagnosticsProvider == nullptr || label == nullptr || phaseName == nullptr) {
            return;
        }

        const double elapsedMilliseconds = diagnosticsProvider->GetPhaseTimingMilliseconds(phaseName);
        if (elapsedMilliseconds < 0.0) {
            return;
        }

        BootLog(std::string("sum ") + label + "=" + std::to_string(elapsedMilliseconds) + "ms");
#else
        (void)diagnosticsProvider;
        (void)label;
        (void)phaseName;
#endif
    }

    void BootLogTimingValue(const char* label, double elapsedMilliseconds) {
        if (label == nullptr || elapsedMilliseconds < 0.0) {
            return;
        }

        BootLog(std::string("sum ") + label + "=" + std::to_string(elapsedMilliseconds) + "ms");
    }

    bool IsPs2DiscRuntimePath(const std::string& path) {
        return path.rfind("cdrom0:", 0) == 0;
    }

    std::string ResolvePs2CookedAssetOpenPath(const std::string& path) {
        if (path.empty() || IsPs2DiscRuntimePath(path)) {
            return path;
        }

        const char* physicalPath = he_get_runtime_ps2_asset_physical_path(path.c_str());
        if (physicalPath == nullptr || physicalPath[0] == '\0') {
            return path;
        }

        return physicalPath;
    }

    bool HasPackagedPhysics3DScenes() {
        std::size_t sceneCount = 0;
        const HERuntimePhysics3DSceneFeatureEntry* sceneEntries = he_runtime_physics3d_scene_feature_entries(&sceneCount);
        if (sceneEntries == nullptr) {
            return false;
        }

        for (std::size_t index = 0; index < sceneCount; index++) {
            const HERuntimePhysics3DSceneFeatureEntry& entry = sceneEntries[index];
            if (entry.FeatureFlags != 0u) {
                return true;
            }
        }

        return false;
    }

    ::Array<uint8_t>* ReadPs2DiscFileBytes(const std::string& path, double& openMilliseconds, double& readMilliseconds) {
        openMilliseconds = 0.0;
        readMilliseconds = 0.0;
        const std::clock_t openStartTicks = std::clock();
        const int fileDescriptor = open(path.c_str(), O_RDONLY);
        const std::clock_t openEndTicks = std::clock();
        openMilliseconds = ResolveMillisecondsFromClockTicks(openStartTicks, openEndTicks);
        if (fileDescriptor < 0) {
            throw std::runtime_error(std::string("PS2 disc file open failed for path: ") + path);
        }

        [[maybe_unused]] auto fileDescriptorGuard = he_cpp_make_scope_exit([fileDescriptor]() {
            close(fileDescriptor);
        });

        const off_t fileLength = lseek(fileDescriptor, 0, SEEK_END);
        if (fileLength < 0) {
            throw std::runtime_error(std::string("PS2 disc file length read failed for path: ") + path);
        }

        if (lseek(fileDescriptor, 0, SEEK_SET) < 0) {
            throw std::runtime_error(std::string("PS2 disc file rewind failed for path: ") + path);
        }

        if (fileLength > static_cast<off_t>(std::numeric_limits<int32_t>::max())) {
            throw std::invalid_argument("PS2 cooked texture payload exceeds buffered runtime limits.");
        }

        ::Array<uint8_t>* bufferedBytes = new ::Array<uint8_t>(static_cast<int32_t>(fileLength));
        const std::clock_t readStartTicks = std::clock();
        std::size_t bufferedOffset = 0;
        const std::size_t totalLength = static_cast<std::size_t>(fileLength);
        while (bufferedOffset < totalLength) {
            const ssize_t bytesRead = read(
                fileDescriptor,
                bufferedBytes->Data + bufferedOffset,
                totalLength - bufferedOffset);
            if (bytesRead <= 0) {
                delete bufferedBytes;
                throw std::runtime_error(std::string("PS2 disc file read ended before buffering completed for path: ") + path);
            }

            bufferedOffset += static_cast<std::size_t>(bytesRead);
        }

        const std::clock_t readEndTicks = std::clock();
        readMilliseconds = ResolveMillisecondsFromClockTicks(readStartTicks, readEndTicks);
        return bufferedBytes;
    }

    std::string BuildLoadedSceneIdsDiagnostic(::SceneManager* sceneManager) {
        if (sceneManager == nullptr) {
            return "null";
        }

        List<HeCppString>* loadedSceneIds = sceneManager->GetLoadedSceneIds();
        if (loadedSceneIds == nullptr) {
            return "null";
        }

        std::string result;
        for (int32_t index = 0; index < loadedSceneIds->get_Count(); index++) {
            if (!result.empty()) {
                result += ",";
            }

            result += (*loadedSceneIds)[index].raw();
        }

        delete loadedSceneIds;
        return result.empty() ? "none" : result;
    }

    bool ShouldCaptureCubeRuntimeDiagnostics(::SceneManager* sceneManager) {
        if (sceneManager == nullptr) {
            return false;
        }

        std::string loadedSceneIds = BuildLoadedSceneIdsDiagnostic(sceneManager);
        return loadedSceneIds == CubeRuntimeDiagnosticSceneId;
    }

    bool IsCubeRuntimeDiagnosticsSceneActive(::Core* engineCore) {
        if (engineCore == nullptr) {
            return false;
        }

        return ShouldCaptureCubeRuntimeDiagnostics(engineCore->get_SceneManager());
    }

    std::string BuildStartupSceneRootSummary(::SceneAsset* sceneAsset) {
        if (sceneAsset == nullptr) {
            return "scene=null";
        }

        Array<::SceneEntityAsset*>* rootEntities = sceneAsset->get_RootEntities();
        const int32_t rootCount = rootEntities != nullptr ? rootEntities->get_Length() : 0;
        std::string summary = "roots=" + std::to_string(rootCount);
        if (rootCount <= 0 || rootEntities == nullptr || (*rootEntities)[0] == nullptr) {
            return summary;
        }

        ::SceneEntityAsset* firstRoot = (*rootEntities)[0];
        Array<::SceneComponentAssetRecord*>* firstRootComponents = firstRoot->get_Components();
        const int32_t componentCount = firstRootComponents != nullptr ? firstRootComponents->get_Length() : 0;
        summary += " firstRootComponents=" + std::to_string(componentCount);
        if (componentCount <= 0 || firstRootComponents == nullptr) {
            return summary;
        }

        summary += " firstComponent=";
        ::SceneComponentAssetRecord* firstComponent = (*firstRootComponents)[0];
        if (firstComponent == nullptr) {
            summary += "null";
            return summary;
        }

        summary += firstComponent->get_ComponentTypeId().raw();
        return summary;
    }

    void PresentBootLogHistoryToDebugConsole() {
        init_scr();
        scr_setbgcolor(0x101010);
        scr_clear();
        scr_setXY(0, 0);

        const int historyCount = static_cast<int>(BootLogHistory.size());
        const int startIndex = std::max(0, historyCount - 30);
        for (int index = startIndex; index < historyCount; index++) {
            scr_printf("[helengine-ps2] %s\n", BootLogHistory[static_cast<size_t>(index)].c_str());
        }
    }

    std::string BuildSceneLoadRuntimeDiagnostics(::Core* engineCore);

    void BootLogRuntimeException(const char* phase, const std::string& detail, ::Core* engineCore, bool includeSceneLoadDiagnostics);

    void BootLogRuntimeException(const char* phase, Exception* exception, ::Core* engineCore, bool includeSceneLoadDiagnostics);

    void BootLogRuntimeException(const char* phase, const std::exception& exception, ::Core* engineCore, bool includeSceneLoadDiagnostics);

    void BootLogUnknownRuntimeException(const char* phase, ::Core* engineCore, bool includeSceneLoadDiagnostics);

    std::string FormatFloat4(const ::float4& value);

    const char* ResolveRenderCommand2DTypeName(::RenderCommand2DType commandType) {
        if (commandType == ::RenderCommand2DType::ClipPush) {
            return "ClipPush";
        } else if (commandType == ::RenderCommand2DType::ClipPop) {
            return "ClipPop";
        } else if (commandType == ::RenderCommand2DType::TexturedQuad) {
            return "TexturedQuad";
        } else if (commandType == ::RenderCommand2DType::GlyphQuad) {
            return "GlyphQuad";
        } else if (commandType == ::RenderCommand2DType::RoundedRect) {
            return "RoundedRect";
        }

        return "Unknown";
    }

    double ResolveSecondsFromClockTicks(std::clock_t startTicks, std::clock_t endTicks) {
        if (endTicks <= startTicks) {
            return 0.0;
        }

        return static_cast<double>(endTicks - startTicks) / static_cast<double>(CLOCKS_PER_SEC);
    }

    std::string FormatMillisecondsFromClockTicks(std::clock_t startTicks, std::clock_t endTicks) {
        const double elapsedMilliseconds = ResolveSecondsFromClockTicks(startTicks, endTicks) * 1000.0;
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "%.3fms", elapsedMilliseconds);
        return std::string(buffer);
    }

    double ResolveMillisecondsFromClockTicks(std::clock_t startTicks, std::clock_t endTicks) {
        return ResolveSecondsFromClockTicks(startTicks, endTicks) * 1000.0;
    }

    std::string FormatOverlayMilliseconds(double milliseconds) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.1f", milliseconds);
        return std::string(buffer);
    }

    /// <summary>
    /// Formats one captured VU1 output triangle as compact integer screen coordinates suitable for HelenUI OCR.
    /// </summary>
    /// <param name="label">Short triangle label placed at the beginning of the row.</param>
    /// <param name="vertex0">First decoded VU1 output vertex.</param>
    /// <param name="vertex1">Second decoded VU1 output vertex.</param>
    /// <param name="vertex2">Third decoded VU1 output vertex.</param>
    /// <returns>A compact row containing all three X/Y coordinate pairs.</returns>
    std::string FormatVuOutputTriangle(
        const char* label,
        const ::float4& vertex0,
        const ::float4& vertex1,
        const ::float4& vertex2) {
        return std::string(label)
            + " " + std::to_string(static_cast<int32_t>(vertex0.X))
            + "," + std::to_string(static_cast<int32_t>(vertex0.Y))
            + "," + std::to_string(static_cast<int32_t>(vertex0.Z))
            + " " + std::to_string(static_cast<int32_t>(vertex1.X))
            + "," + std::to_string(static_cast<int32_t>(vertex1.Y))
            + "," + std::to_string(static_cast<int32_t>(vertex1.Z))
            + " " + std::to_string(static_cast<int32_t>(vertex2.X))
            + "," + std::to_string(static_cast<int32_t>(vertex2.Y))
            + "," + std::to_string(static_cast<int32_t>(vertex2.Z));
    }

    void ApplyPlatformPerformanceOverlayRows(::Core* engineCore) {
        if (engineCore == nullptr) {
            return;
        }

        if (FrameTimingOverlayLine1.empty()
            && FrameTimingOverlayLine2.empty()
            && FrameTimingOverlayDetailLine.empty()
            && FrameTimingOverlayAdditionalText.empty()) {
            return;
        }

        engineCore->SetPerformanceOverlayTextRows(
            true,
            FrameTimingOverlayLine1,
            FrameTimingOverlayLine2,
            FrameTimingOverlayDetailLine,
            FrameTimingOverlayAdditionalText);
    }

    void RecordRenderManagerTimingSample(const helengine::ps2::Ps2RenderManager3D& renderManager3DBackend) {
        if (!EnableFrameTimingDiagnostics) {
            return;
        }

        const helengine::ps2::Ps2RenderPerformanceMetrics& metrics = renderManager3DBackend.GetLastPerformanceMetrics();
        FrameTimingProxySyncMilliseconds += metrics.ProxySyncMilliseconds;
        FrameTimingFramePlanMilliseconds += metrics.FramePlanMilliseconds;
        FrameTimingVuBatchBuildMilliseconds += metrics.VuBatchBuildMilliseconds;
        FrameTimingVuBatchDispatchCount += static_cast<double>(renderManager3DBackend.GetLastVuBatchDispatchCount());
        FrameTimingFastTexturedSourceTriangleCount += static_cast<double>(renderManager3DBackend.GetLastFastTexturedSourceTriangleCount());
        FrameTimingClippedTexturedSourceTriangleCount += static_cast<double>(renderManager3DBackend.GetLastClippedTexturedSourceTriangleCount());
        FrameTimingRejectedTexturedSourceTriangleCount += static_cast<double>(renderManager3DBackend.GetLastRejectedTexturedSourceTriangleCount());
        FrameTimingGeneratedClippedTexturedTriangleCount += static_cast<double>(renderManager3DBackend.GetLastGeneratedClippedTexturedTriangleCount());
        FrameTimingClippedTexturedBatchCount += static_cast<double>(renderManager3DBackend.GetLastClippedTexturedBatchCount());
        FrameTimingVuTriangleSetupMilliseconds += renderManager3DBackend.GetLastVuTriangleSetupMilliseconds();
        FrameTimingVuTrianglePrepMilliseconds += renderManager3DBackend.GetLastVuTrianglePrepMilliseconds();
        FrameTimingVuTriangleEmitMilliseconds += renderManager3DBackend.GetLastVuTriangleEmitMilliseconds();
        FrameTimingVuTriangleLightingMilliseconds += renderManager3DBackend.GetLastVuTriangleLightingMilliseconds();
        FrameTimingVuTrianglePayloadFillMilliseconds += renderManager3DBackend.GetLastVuTrianglePayloadFillMilliseconds();
        FrameTimingVuPacketAssemblyMilliseconds += renderManager3DBackend.GetLastVuPacketAssemblyMilliseconds();
        FrameTimingTexturedVuStateBuildMilliseconds += renderManager3DBackend.GetLastTexturedVuStateBuildMilliseconds();
        FrameTimingTexturedVuCommandEncodeMilliseconds += renderManager3DBackend.GetLastTexturedVuCommandEncodeMilliseconds();
        FrameTimingVuWaitMilliseconds += metrics.VifReuseWaitMilliseconds;
        FrameTimingVuSubmitMilliseconds += metrics.VifSubmitMilliseconds;
        FrameTimingVuPacketEncodeMilliseconds += metrics.PacketEncodeMilliseconds;
        FrameTimingVifDrainMilliseconds += metrics.VifDrainMilliseconds;
        FrameTimingGifDrainMilliseconds += metrics.GifDrainMilliseconds;
        FrameTimingLegacyOpaqueMilliseconds += metrics.LegacyOpaqueMilliseconds;
        FrameTimingLegacyOpaqueTriangleCount += static_cast<double>(metrics.LegacyOpaqueTriangleCount);
        FrameTimingSubmittedTriangleCount += static_cast<double>(metrics.SubmittedTriangleCount);
        FrameTimingTexturedSubmittedTriangleCount += static_cast<double>(renderManager3DBackend.GetLastTexturedSubmittedTriangleCount());
        FrameTimingUntexturedSubmittedTriangleCount += static_cast<double>(renderManager3DBackend.GetLastUntexturedSubmittedTriangleCount());
        FrameTimingTexturedPacketCacheBuildCount += static_cast<double>(renderManager3DBackend.GetLastTexturedPacketCacheBuildCount());
        FrameTimingFrustumRejectedBatchCount += static_cast<double>(renderManager3DBackend.GetLastFrustumRejectedBatchCount());
        FrameTimingFrustumRejectedSliceCount += static_cast<double>(renderManager3DBackend.GetLastFrustumRejectedSliceCount());
        FrameTimingVifPacketByteCount += static_cast<double>(metrics.VifPacketByteCount);
        FrameTimingCompatibleUntexturedGroupCount += static_cast<double>(metrics.CompatibleUntexturedGroupCount);
    }

    void RecordFrameTimingSample(
        const helengine::ps2::Ps2RenderManager3D& renderManager3DBackend,
        double updateSeconds,
        double draw3dSeconds,
        double gifWaitSeconds,
        double draw2dSeconds,
        double drawSeconds,
        double presentSeconds,
        double physicsMilliseconds) {
        if (!EnableFrameTimingDiagnostics) {
            return;
        }

        FrameTimingUpdateSeconds += updateSeconds;
        FrameTimingDraw3dSeconds += draw3dSeconds;
        FrameTimingGifWaitSeconds += gifWaitSeconds;
        FrameTimingDraw2dSeconds += draw2dSeconds;
        FrameTimingDraw2dCommandBuildMilliseconds += LastRender2dCommandBuildMilliseconds;
        FrameTimingDraw2dCommandPlaybackMilliseconds += LastRender2dCommandPlaybackMilliseconds;
        FrameTimingDrawSeconds += drawSeconds;
        FrameTimingPresentSeconds += presentSeconds;
        FrameTimingPhysicsMilliseconds += physicsMilliseconds;
        FrameTimingFrameCount += 1;
        if (FrameTimingFrameCount < FrameTimingSampleFrameCount) {
            return;
        }

        const double sampledFrameCount = static_cast<double>(FrameTimingFrameCount);
        const double averageUpdateMilliseconds = (FrameTimingUpdateSeconds / sampledFrameCount) * 1000.0;
        const double averageDraw3dMilliseconds = (FrameTimingDraw3dSeconds / sampledFrameCount) * 1000.0;
        const double averageGifWaitMilliseconds = (FrameTimingGifWaitSeconds / sampledFrameCount) * 1000.0;
        const double averageDraw2dMilliseconds = (FrameTimingDraw2dSeconds / sampledFrameCount) * 1000.0;
        const double averageDraw2dCommandBuildMilliseconds = FrameTimingDraw2dCommandBuildMilliseconds / sampledFrameCount;
        const double averageDraw2dCommandPlaybackMilliseconds = FrameTimingDraw2dCommandPlaybackMilliseconds / sampledFrameCount;
        const double averageDrawMilliseconds = (FrameTimingDrawSeconds / sampledFrameCount) * 1000.0;
        const double averagePresentMilliseconds = (FrameTimingPresentSeconds / sampledFrameCount) * 1000.0;
        const double averagePhysicsMilliseconds = FrameTimingPhysicsMilliseconds / sampledFrameCount;
        const double averageRenderMilliseconds = averageDraw3dMilliseconds + averageGifWaitMilliseconds;
        const double averageProxySyncMilliseconds = FrameTimingProxySyncMilliseconds / sampledFrameCount;
        const double averageFramePlanMilliseconds = FrameTimingFramePlanMilliseconds / sampledFrameCount;
        const double averageVuBatchBuildMilliseconds = FrameTimingVuBatchBuildMilliseconds / sampledFrameCount;
        const double averageVuBatchDispatchCount = FrameTimingVuBatchDispatchCount / sampledFrameCount;
        const double averageFastTexturedSourceTriangleCount = FrameTimingFastTexturedSourceTriangleCount / sampledFrameCount;
        const double averageClippedTexturedSourceTriangleCount = FrameTimingClippedTexturedSourceTriangleCount / sampledFrameCount;
        const double averageRejectedTexturedSourceTriangleCount = FrameTimingRejectedTexturedSourceTriangleCount / sampledFrameCount;
        const double averageGeneratedClippedTexturedTriangleCount = FrameTimingGeneratedClippedTexturedTriangleCount / sampledFrameCount;
        const double averageClippedTexturedBatchCount = FrameTimingClippedTexturedBatchCount / sampledFrameCount;
        const double averageVuTriangleSetupMilliseconds = FrameTimingVuTriangleSetupMilliseconds / sampledFrameCount;
        const double averageVuTrianglePrepMilliseconds = FrameTimingVuTrianglePrepMilliseconds / sampledFrameCount;
        const double averageVuTriangleEmitMilliseconds = FrameTimingVuTriangleEmitMilliseconds / sampledFrameCount;
        const double averageVuTriangleLightingMilliseconds = FrameTimingVuTriangleLightingMilliseconds / sampledFrameCount;
        const double averageVuTrianglePayloadFillMilliseconds = FrameTimingVuTrianglePayloadFillMilliseconds / sampledFrameCount;
        const double averageVuPacketAssemblyMilliseconds = FrameTimingVuPacketAssemblyMilliseconds / sampledFrameCount;
        const double averageTexturedVuStateBuildMilliseconds = FrameTimingTexturedVuStateBuildMilliseconds / sampledFrameCount;
        const double averageTexturedVuCommandEncodeMilliseconds = FrameTimingTexturedVuCommandEncodeMilliseconds / sampledFrameCount;
        const double averageVuWaitMilliseconds = FrameTimingVuWaitMilliseconds / sampledFrameCount;
        const double averageVuSubmitMilliseconds = FrameTimingVuSubmitMilliseconds / sampledFrameCount;
        const double averageVuPacketEncodeMilliseconds = FrameTimingVuPacketEncodeMilliseconds / sampledFrameCount;
        const double averageVifDrainMilliseconds = FrameTimingVifDrainMilliseconds / sampledFrameCount;
        const double averageGifDrainMilliseconds = FrameTimingGifDrainMilliseconds / sampledFrameCount;
        const double averageLegacyOpaqueMilliseconds = FrameTimingLegacyOpaqueMilliseconds / sampledFrameCount;
        const double averageLegacyOpaqueTriangleCount = FrameTimingLegacyOpaqueTriangleCount / sampledFrameCount;
        const double averageSubmittedTriangleCount = FrameTimingSubmittedTriangleCount / sampledFrameCount;
        const double averageTexturedSubmittedTriangleCount = FrameTimingTexturedSubmittedTriangleCount / sampledFrameCount;
        const double averageUntexturedSubmittedTriangleCount = FrameTimingUntexturedSubmittedTriangleCount / sampledFrameCount;
        const double averageTexturedPacketCacheBuildCount = FrameTimingTexturedPacketCacheBuildCount / sampledFrameCount;
        const double averageFrustumRejectedBatchCount = FrameTimingFrustumRejectedBatchCount / sampledFrameCount;
        const double averageFrustumRejectedSliceCount = FrameTimingFrustumRejectedSliceCount / sampledFrameCount;
        const double averageVifPacketByteCount = FrameTimingVifPacketByteCount / sampledFrameCount;
        const double averageCompatibleUntexturedGroupCount = FrameTimingCompatibleUntexturedGroupCount / sampledFrameCount;
        const double averageSetMilliseconds = averageProxySyncMilliseconds
            + averageFramePlanMilliseconds
            + averageVuBatchBuildMilliseconds
            + averageVuTrianglePrepMilliseconds
            + averageVuTriangleEmitMilliseconds
            + averageVuTriangleLightingMilliseconds
            + averageVuTrianglePayloadFillMilliseconds
            + averageVuPacketAssemblyMilliseconds
            + averageVuPacketEncodeMilliseconds;
        const double totalSeconds = FrameTimingUpdateSeconds + FrameTimingDrawSeconds + FrameTimingPresentSeconds;
        const double averageFramesPerSecond = totalSeconds <= 0.0 ? 0.0 : sampledFrameCount / totalSeconds;
        BootLog(
            "frame timing avg updateMs="
            + std::to_string(averageUpdateMilliseconds)
            + " draw3dMs="
            + std::to_string(averageDraw3dMilliseconds)
            + " gifWaitMs="
            + std::to_string(averageGifWaitMilliseconds)
            + " draw2dMs="
            + std::to_string(averageDraw2dMilliseconds)
            + " draw2dBuildMs="
            + std::to_string(averageDraw2dCommandBuildMilliseconds)
            + " draw2dPlaybackMs="
            + std::to_string(averageDraw2dCommandPlaybackMilliseconds)
            + " drawMs="
            + std::to_string(averageDrawMilliseconds)
            + " physicsMs="
            + std::to_string(averagePhysicsMilliseconds)
            + " presentMs="
            + std::to_string(averagePresentMilliseconds)
            + " setMs="
            + std::to_string(averageSetMilliseconds)
            + " syncMs="
            + std::to_string(averageProxySyncMilliseconds)
            + " planMs="
            + std::to_string(averageFramePlanMilliseconds)
            + " buildMs="
            + std::to_string(averageVuBatchBuildMilliseconds)
            + " setupMs="
            + std::to_string(averageVuTriangleSetupMilliseconds)
            + " encMs="
            + std::to_string(averageVuPacketEncodeMilliseconds)
            + " prepMs="
            + std::to_string(averageVuTrianglePrepMilliseconds)
            + " emitMs="
            + std::to_string(averageVuTriangleEmitMilliseconds)
            + " lgtMs="
            + std::to_string(averageVuTriangleLightingMilliseconds)
            + " tplMs="
            + std::to_string(averageVuTrianglePayloadFillMilliseconds)
            + " asmMs="
            + std::to_string(averageVuPacketAssemblyMilliseconds)
            + " wtMs="
            + std::to_string(averageVuWaitMilliseconds)
            + " subMs="
            + std::to_string(averageVuSubmitMilliseconds)
            + " gifMs="
            + std::to_string(averageGifDrainMilliseconds)
            + " legMs="
            + std::to_string(averageLegacyOpaqueMilliseconds)
            + " legTri="
            + std::to_string(averageLegacyOpaqueTriangleCount)
            + " pktBytes="
            + std::to_string(averageVifPacketByteCount)
            + " grp="
            + std::to_string(averageCompatibleUntexturedGroupCount)
            + " disp="
            + std::to_string(averageVuBatchDispatchCount)
            + " fps="
            + std::to_string(averageFramesPerSecond));
#if HE_PS2_MENU_BENCHMARK
        BootLog(FrameTimingCommandProfileSink.CompleteWindow(
            FrameTimingFrameCount, FrameTimingDraw2dCommandBuildMilliseconds));
        BootLog(FrameTimingPlaybackProfile.CompleteWindow(
            FrameTimingFrameCount, averageDraw2dCommandPlaybackMilliseconds));
        if (FrameTimingCommandListBuilder != nullptr) {
            BootLog("draw2d command reuse budgetBytes=" + std::to_string(FrameTimingTextCommandReuseBudgetBytes)
                + " metadataCapacityBytes=" + std::to_string(FrameTimingCommandListBuilder->get_TextCommandReuseMetadataCapacityBytes())
                + " textCapacity=" + std::to_string(FrameTimingCommandListBuilder->get_TextCommandReuseTextCapacity())
                + " metricCapacity=" + std::to_string(FrameTimingCommandListBuilder->get_TextCommandReuseMetricCapacity())
                + " cachedGlyphCount=" + std::to_string(FrameTimingCommandListBuilder->get_CachedGlyphCount()));
        }
#endif
#if !HE_PS2_MENU_BENCHMARK
        const double averageFrameMilliseconds = averageFramesPerSecond <= 0.0 ? 0.0 : 1000.0 / averageFramesPerSecond;
        if (EnableVuOutputReadbackOverlayDiagnostics) {
            const ::float4 vuTriangleVertexA0 = renderManager3DBackend.GetLastVuOutputTriangleVertexA0();
            const ::float4 vuTriangleVertexA1 = renderManager3DBackend.GetLastVuOutputTriangleVertexA1();
            const ::float4 vuTriangleVertexA2 = renderManager3DBackend.GetLastVuOutputTriangleVertexA2();
            const ::float4 vuTriangleVertexB0 = renderManager3DBackend.GetLastVuOutputTriangleVertexB0();
            const ::float4 vuTriangleVertexB1 = renderManager3DBackend.GetLastVuOutputTriangleVertexB1();
            const ::float4 vuTriangleVertexB2 = renderManager3DBackend.GetLastVuOutputTriangleVertexB2();
            FrameTimingOverlayLine1 =
                std::string(FrameTimingOverlayBuildNumber)
                + " F" + std::to_string(renderManager3DBackend.GetLastFastTexturedSourceTriangleCount())
                + " C" + std::to_string(renderManager3DBackend.GetLastClippedTexturedSourceTriangleCount())
                + " G" + std::to_string(renderManager3DBackend.GetLastGeneratedClippedTexturedTriangleCount())
                + " R" + std::to_string(renderManager3DBackend.GetLastRejectedTexturedSourceTriangleCount())
                + " N" + std::to_string(renderManager3DBackend.GetLastVuOutputTriangleCount())
                + " S" + std::to_string(renderManager3DBackend.GetLastSubmittedTriangleCount())
                + " E" + std::to_string(renderManager3DBackend.GetLastEmittedClippedBatchTriangleCount());
            FrameTimingOverlayLine2 = FormatVuOutputTriangle(
                "A",
                vuTriangleVertexA0,
                vuTriangleVertexA1,
                vuTriangleVertexA2);
            FrameTimingOverlayDetailLine = FormatVuOutputTriangle(
                "B",
                vuTriangleVertexB0,
                vuTriangleVertexB1,
                vuTriangleVertexB2);
            const ::float4x4 lastFrameView = renderManager3DBackend.GetLastFrameView();
            FrameTimingOverlayAdditionalText =
                std::string("V1 ") + std::to_string(static_cast<double>(lastFrameView.M11)) + "," + std::to_string(static_cast<double>(lastFrameView.M12)) + "," + std::to_string(static_cast<double>(lastFrameView.M13)) + "," + std::to_string(static_cast<double>(lastFrameView.M14))
                + "\nV2 " + std::to_string(static_cast<double>(lastFrameView.M21)) + "," + std::to_string(static_cast<double>(lastFrameView.M22)) + "," + std::to_string(static_cast<double>(lastFrameView.M23)) + "," + std::to_string(static_cast<double>(lastFrameView.M24))
                + "\nV3 " + std::to_string(static_cast<double>(lastFrameView.M31)) + "," + std::to_string(static_cast<double>(lastFrameView.M32)) + "," + std::to_string(static_cast<double>(lastFrameView.M33)) + "," + std::to_string(static_cast<double>(lastFrameView.M34))
                + "\nV4 " + std::to_string(static_cast<double>(lastFrameView.M41)) + "," + std::to_string(static_cast<double>(lastFrameView.M42)) + "," + std::to_string(static_cast<double>(lastFrameView.M43)) + "," + std::to_string(static_cast<double>(lastFrameView.M44));
        } else {
            FrameTimingOverlayLine1 =
                std::string(FrameTimingOverlayBuildNumber)
                + " Phy "
                + FormatOverlayMilliseconds(averagePhysicsMilliseconds)
                + " 3D "
                + FormatOverlayMilliseconds(averageDraw3dMilliseconds)
                + " 2D "
                + FormatOverlayMilliseconds(averageDraw2dMilliseconds)
                + " Set "
                + FormatOverlayMilliseconds(averageSetMilliseconds)
                + " Sync "
                + FormatOverlayMilliseconds(averageProxySyncMilliseconds);
            FrameTimingOverlayLine2 =
                std::string("State ")
                + FormatOverlayMilliseconds(averageTexturedVuStateBuildMilliseconds)
                + " Cmd "
                + FormatOverlayMilliseconds(averageTexturedVuCommandEncodeMilliseconds)
                + " Setup "
                + FormatOverlayMilliseconds(averageVuTriangleSetupMilliseconds)
                + " Enc "
                + FormatOverlayMilliseconds(averageVuPacketEncodeMilliseconds)
                + " Prep "
                + FormatOverlayMilliseconds(averageVuTrianglePrepMilliseconds);
            FrameTimingOverlayDetailLine =
                std::string("Emit ")
                + FormatOverlayMilliseconds(averageVuTriangleEmitMilliseconds)
                + " Lit "
                + FormatOverlayMilliseconds(averageVuTriangleLightingMilliseconds)
                + " Pay "
                + FormatOverlayMilliseconds(averageVuTrianglePayloadFillMilliseconds)
                + " Asm "
                + FormatOverlayMilliseconds(averageVuPacketAssemblyMilliseconds)
                + " Vif "
                + FormatOverlayMilliseconds(averageVuWaitMilliseconds)
                + " Sub "
                + FormatOverlayMilliseconds(averageVuSubmitMilliseconds);
            FrameTimingOverlayAdditionalText =
                std::string("F ")
                + std::to_string(static_cast<int>(averageFastTexturedSourceTriangleCount))
                + " C "
                + std::to_string(static_cast<int>(averageClippedTexturedSourceTriangleCount))
                + " R "
                + std::to_string(static_cast<int>(averageRejectedTexturedSourceTriangleCount))
                + " G "
                + std::to_string(static_cast<int>(averageGeneratedClippedTexturedTriangleCount))
                + " CB "
                + std::to_string(static_cast<int>(averageClippedTexturedBatchCount));
        }
        FrameTimingOverlayPending = true;
        FrameTimingOverlayPresented = false;
#endif
        FrameTimingSampleCompleted = true;
        FrameTimingUpdateSeconds = 0.0;
        FrameTimingDraw3dSeconds = 0.0;
        FrameTimingGifWaitSeconds = 0.0;
        FrameTimingDraw2dSeconds = 0.0;
        FrameTimingDraw2dCommandBuildMilliseconds = 0.0;
        FrameTimingDraw2dCommandPlaybackMilliseconds = 0.0;
        FrameTimingDrawSeconds = 0.0;
        FrameTimingPresentSeconds = 0.0;
        FrameTimingPhysicsMilliseconds = 0.0;
        FrameTimingProxySyncMilliseconds = 0.0;
        FrameTimingFramePlanMilliseconds = 0.0;
        FrameTimingVuBatchBuildMilliseconds = 0.0;
        FrameTimingVuBatchDispatchCount = 0.0;
        FrameTimingFastTexturedSourceTriangleCount = 0.0;
        FrameTimingClippedTexturedSourceTriangleCount = 0.0;
        FrameTimingRejectedTexturedSourceTriangleCount = 0.0;
        FrameTimingGeneratedClippedTexturedTriangleCount = 0.0;
        FrameTimingClippedTexturedBatchCount = 0.0;
        FrameTimingVuTriangleSetupMilliseconds = 0.0;
        FrameTimingVuTrianglePrepMilliseconds = 0.0;
        FrameTimingVuTriangleEmitMilliseconds = 0.0;
        FrameTimingVuTriangleLightingMilliseconds = 0.0;
        FrameTimingVuTrianglePayloadFillMilliseconds = 0.0;
        FrameTimingVuPacketAssemblyMilliseconds = 0.0;
        FrameTimingTexturedVuStateBuildMilliseconds = 0.0;
        FrameTimingTexturedVuCommandEncodeMilliseconds = 0.0;
        FrameTimingVuWaitMilliseconds = 0.0;
        FrameTimingVuSubmitMilliseconds = 0.0;
        FrameTimingVuPacketEncodeMilliseconds = 0.0;
        FrameTimingVifDrainMilliseconds = 0.0;
        FrameTimingGifDrainMilliseconds = 0.0;
        FrameTimingLegacyOpaqueMilliseconds = 0.0;
        FrameTimingLegacyOpaqueTriangleCount = 0.0;
        FrameTimingSubmittedTriangleCount = 0.0;
        FrameTimingTexturedSubmittedTriangleCount = 0.0;
        FrameTimingUntexturedSubmittedTriangleCount = 0.0;
        FrameTimingTexturedPacketCacheBuildCount = 0.0;
        FrameTimingFrustumRejectedBatchCount = 0.0;
        FrameTimingFrustumRejectedSliceCount = 0.0;
        FrameTimingVifPacketByteCount = 0.0;
        FrameTimingCompatibleUntexturedGroupCount = 0.0;
        FrameTimingFrameCount = 0;
    }

    void PublishCubeRuntimeOverlayMetrics(const helengine::ps2::Ps2RenderManager3D& renderManager3DBackend) {
        FrameTimingOverlayLine1 =
            std::string("P:")
            + std::to_string(renderManager3DBackend.GetLastProxyCount())
            + " B:"
            + std::to_string(renderManager3DBackend.GetLastVuBatchDispatchCount())
            + " T:"
            + std::to_string(renderManager3DBackend.GetLastSubmittedTriangleCount())
            + " Ph:"
            + std::to_string(renderManager3DBackend.GetLastVuPacketPhase());
        const ::float4 screenBounds = renderManager3DBackend.GetLastSubmittedScreenBounds();
        FrameTimingOverlayLine2 =
            std::string("SB:")
            + std::to_string(static_cast<int32_t>(screenBounds.X))
            + ","
            + std::to_string(static_cast<int32_t>(screenBounds.Y))
            + ","
            + std::to_string(static_cast<int32_t>(screenBounds.Z))
            + ","
            + std::to_string(static_cast<int32_t>(screenBounds.W));
        FrameTimingOverlayPending = true;
        FrameTimingOverlayPresented = false;
    }

    void EnsureDebugConsole() {
        if (DebugConsoleReady) {
            return;
        }

        init_scr();
        scr_setbgcolor(0x101010);
        scr_clear();
        DebugConsoleReady = true;
    }

    void AppendBootLogToHostFile(const char* message) {
        if (message == nullptr) {
            return;
        }

        const std::string hostLogLine = std::string("[helengine-ps2] ") + message + "\n";
        const char* hostLogCandidates[] = { BootLogHostFilePath, BootLogHostFallbackFilePath };
        for (const char* candidatePath : hostLogCandidates) {
            int hostLogFileDescriptor = open(candidatePath, O_CREAT | O_WRONLY | O_APPEND, 0666);
            if (hostLogFileDescriptor < 0) {
                continue;
            }

            const int bytesWritten = static_cast<int>(write(hostLogFileDescriptor, hostLogLine.c_str(), hostLogLine.size()));
            close(hostLogFileDescriptor);
            if (!BootLogHostFileStatusPrinted) {
                const std::string diagnostic = bytesWritten < static_cast<int>(hostLogLine.size())
                    ? std::string("host log write failed bytes=") + std::to_string(bytesWritten)
                    : std::string("host log write ok path=") + candidatePath + std::string(" bytes=") + std::to_string(bytesWritten);
                PrintHostLogStatusLine(diagnostic);
                BootLogHostFileStatusPrinted = true;
            }

            return;
        }

        if (!BootLogHostFileStatusPrinted) {
            const std::string diagnostic = std::string("host log open failed errno=") + std::to_string(errno);
            PrintHostLogStatusLine(diagnostic);
            BootLogHostFileStatusPrinted = true;
        }
    }

    void PrintHostLogStatusLine(const std::string& message) {
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
        helengine::ps2::ActivePs2Benchmark().DiagnosticIo();
#endif
        BootLogHistory.push_back(message);
        TrimBootLogHistory();
        std::printf("[helengine-ps2] %s\n", message.c_str());
        std::fflush(stdout);
    }

    void TrimBootLogHistory() {
        if (BootLogHistory.size() <= static_cast<std::size_t>(BootLogHistoryMaxEntries)) {
            return;
        }

        const std::size_t removeCount = BootLogHistory.size() - static_cast<std::size_t>(BootLogHistoryMaxEntries);
        const std::vector<std::string>::difference_type removeDistance = static_cast<std::vector<std::string>::difference_type>(removeCount);
        BootLogHistory.erase(BootLogHistory.begin(), BootLogHistory.begin() + removeDistance);
    }

    void HostLogOnly(const char* message) {
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
        helengine::ps2::ActivePs2Benchmark().DiagnosticIo();
#endif
        if (message == nullptr) {
            return;
        }

        std::printf("[helengine-ps2] %s\n", message);
        std::fflush(stdout);
        AppendBootLogToHostFile(message);
    }

    void HostLogOnly(const std::string& message) {
        HostLogOnly(message.c_str());
    }

    void BootLog(const char* message) {
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
        helengine::ps2::ActivePs2Benchmark().DiagnosticIo();
#endif
        BootLogHistory.push_back(message != nullptr ? message : "");
        TrimBootLogHistory();
        std::printf("[helengine-ps2] %s\n", message);
        std::fflush(stdout);
        AppendBootLogToHostFile(message);
    }

    void BootLog(const std::string& message) {
        BootLog(message.c_str());
    }

    /// <summary>Logs managed text using the native logger's existing empty representation for null.</summary>
    void BootLog(const HeCppString& message) {
        BootLog(message.is_null() ? "" : message.raw().c_str());
    }

    std::string BuildSceneLoadRuntimeDiagnostics(::Core* engineCore) {
        if (engineCore == nullptr) {
            return std::string();
        }

        ::SceneManager* sceneManager = engineCore->get_SceneManager();
        auto* sceneLoadService = engineCore->get_SceneLoadService();
        if (sceneManager == nullptr && sceneLoadService == nullptr) {
            return std::string();
        }

        return std::string(" sceneTrace=")
            + (sceneManager != nullptr ? sceneManager->get_LastTraceStage().raw() : std::string("null"))
            + " sceneLoadTrace="
            + (sceneLoadService != nullptr ? sceneLoadService->get_LastTraceStage().raw() : std::string("null"))
            + " rootIndex="
            + std::to_string(sceneLoadService != nullptr ? sceneLoadService->get_LastTraceRootEntityIndex() : -1)
            + " depth="
            + std::to_string(sceneLoadService != nullptr ? sceneLoadService->get_LastTraceEntityDepth() : -1)
            + " component="
            + (sceneLoadService != nullptr ? sceneLoadService->get_LastTraceComponentTypeId().raw() : std::string("null"))
            + " textStage="
            + (sceneLoadService != nullptr ? sceneLoadService->get_LastTextLoadStage().raw() : std::string("null"))
            + " textureStage="
            + (sceneLoadService != nullptr ? sceneLoadService->get_LastTextureLoadStage().raw() : std::string("null"))
            + " texturePath="
            + (sceneLoadService != nullptr ? sceneLoadService->get_LastTextureRelativePath().raw() : std::string("null"))
            + " fontPath="
            + (sceneLoadService != nullptr ? sceneLoadService->get_LastTextFontRelativePath().raw() : std::string("null"))
            + " fontDeserialize="
            + (sceneLoadService != nullptr ? sceneLoadService->get_LastFontDeserializeStage().raw() : std::string("null"));
    }

    void BootLogRuntimeException(const char* phase, const std::string& detail, ::Core* engineCore, bool includeSceneLoadDiagnostics) {
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
        auto& benchmark=helengine::ps2::ActivePs2Benchmark();
        benchmark.AbortFrame();
        benchmark.Emit(EmitBenchmarkLine,nullptr);
#endif
        std::string message = std::string(phase) + " exception: " + detail;
        if (includeSceneLoadDiagnostics) {
            message += BuildSceneLoadRuntimeDiagnostics(engineCore);
        }

        BootLog(message);
    }

    void BootLogRuntimeException(const char* phase, Exception* exception, ::Core* engineCore, bool includeSceneLoadDiagnostics) {
        BootLogRuntimeException(
            phase,
            exception != nullptr ? exception->what() : std::string("null"),
            engineCore,
            includeSceneLoadDiagnostics);
    }

    void BootLogRuntimeException(const char* phase, const std::exception& exception, ::Core* engineCore, bool includeSceneLoadDiagnostics) {
        BootLogRuntimeException(phase, exception.what(), engineCore, includeSceneLoadDiagnostics);
    }

    void BootLogUnknownRuntimeException(const char* phase, ::Core* engineCore, bool includeSceneLoadDiagnostics) {
        BootLogRuntimeException(phase, "unknown", engineCore, includeSceneLoadDiagnostics);
    }

    std::string FormatFloat4(const ::float4& value) {
        return "("
            + std::to_string(static_cast<double>(value.X))
            + ","
            + std::to_string(static_cast<double>(value.Y))
            + ","
            + std::to_string(static_cast<double>(value.Z))
            + ","
            + std::to_string(static_cast<double>(value.W))
            + ")";
    }

    std::string FormatByte4(const ::byte4& value) {
        return "("
            + std::to_string(static_cast<int>(value.X))
            + ","
            + std::to_string(static_cast<int>(value.Y))
            + ","
            + std::to_string(static_cast<int>(value.Z))
            + ","
            + std::to_string(static_cast<int>(value.W))
            + ")";
    }

    void BootLogDiscProbe(const char* label, const char* path) {
        bool exists = File::Exists(path);
        BootLog(std::string(label) + ": exists=" + (exists ? "true" : "false") + " path=" + path);
        std::FILE* directFile = std::fopen(path, "rb");
        BootLog(std::string(label) + ": fopen=" + (directFile != nullptr ? "true" : "false"));
        if (directFile != nullptr) {
            std::fclose(directFile);
        }
        if (!exists) {
            return;
        }

        try {
            FileStream* stream = File::OpenRead(path);
            if (stream == nullptr) {
                BootLog(std::string(label) + ": open returned null");
                return;
            }

            BootLog(std::string(label) + ": open length=" + std::to_string(stream->Length()));
            delete stream;
        } catch (Exception* exception) {
            BootLog(std::string(label) + ": open exception=" + (exception != nullptr ? exception->what() : "null"));
            delete exception;
        } catch (const std::exception& exception) {
            BootLog(std::string(label) + ": open std exception=" + exception.what());
        } catch (...) {
            BootLog(std::string(label) + ": open unknown exception");
        }
    }

    void DrawCubeSpriteDiagnosticsFrame(GSGLOBAL* gsGlobal) {
        if (gsGlobal == nullptr) {
            return;
        }

        gsKit_set_test(gsGlobal, GS_ATEST_OFF);
        gsKit_set_primalpha(gsGlobal, GS_SETREG_ALPHA(0, 0, 0, 0, 0), 0);
        gsGlobal->PrimAlphaEnable = GS_SETTING_OFF;
        gsKit_prim_sprite(
            gsGlobal,
            CubeSpriteDiagnosticLeft,
            CubeSpriteDiagnosticTop,
            CubeSpriteDiagnosticRight,
            CubeSpriteDiagnosticBottom,
            0.0f,
            GS_SETREG_RGBAQ(0xD0, 0x30, 0x30, 0x80, 0x00));
    }

    void DrawCubeTriangle2dDiagnosticsFrame(GSGLOBAL* gsGlobal) {
        if (gsGlobal == nullptr) {
            return;
        }

        const u64 darkerRed = GS_SETREG_RGBAQ(0xA0, 0x20, 0x20, 0x80, 0x00);
        const u64 lighterRed = GS_SETREG_RGBAQ(0xD0, 0x50, 0x50, 0x80, 0x00);
        gsKit_set_test(gsGlobal, GS_ATEST_OFF);
        gsKit_set_primalpha(gsGlobal, GS_SETREG_ALPHA(0, 0, 0, 0, 0), 0);
        gsGlobal->PrimAlphaEnable = GS_SETTING_OFF;
        gsKit_prim_triangle_gouraud(
            gsGlobal,
            CubeTriangle2dVertexA0X,
            CubeTriangle2dVertexA0Y,
            CubeTriangle2dVertexA1X,
            CubeTriangle2dVertexA1Y,
            CubeTriangle2dVertexA2X,
            CubeTriangle2dVertexA2Y,
            1.0f,
            darkerRed,
            darkerRed,
            darkerRed);
        gsKit_prim_triangle_gouraud(
            gsGlobal,
            CubeTriangle2dVertexB0X,
            CubeTriangle2dVertexB0Y,
            CubeTriangle2dVertexB1X,
            CubeTriangle2dVertexB1Y,
            CubeTriangle2dVertexB2X,
            CubeTriangle2dVertexB2Y,
            1.0f,
            lighterRed,
            lighterRed,
            lighterRed);
    }

    void DrawCubeTriangle3dDiagnosticsFrame(GSGLOBAL* gsGlobal) {
        if (gsGlobal == nullptr) {
            return;
        }

        const u64 darkerRed = GS_SETREG_RGBAQ(0xA0, 0x20, 0x20, 0x80, 0x00);
        const u64 lighterRed = GS_SETREG_RGBAQ(0xD0, 0x50, 0x50, 0x80, 0x00);
        gsKit_set_test(gsGlobal, GS_ATEST_OFF);
        gsKit_set_primalpha(gsGlobal, GS_SETREG_ALPHA(0, 0, 0, 0, 0), 0);
        gsGlobal->PrimAlphaEnable = GS_SETTING_OFF;
        gsKit_prim_triangle_gouraud_3d(
            gsGlobal,
            CubeTriangle2dVertexA0X, CubeTriangle2dVertexA0Y, CubeTriangle3dDiagnosticDepth,
            CubeTriangle2dVertexA1X, CubeTriangle2dVertexA1Y, CubeTriangle3dDiagnosticDepth,
            CubeTriangle2dVertexA2X, CubeTriangle2dVertexA2Y, CubeTriangle3dDiagnosticDepth,
            darkerRed,
            darkerRed,
            darkerRed);
        gsKit_prim_triangle_gouraud_3d(
            gsGlobal,
            CubeTriangle2dVertexB0X, CubeTriangle2dVertexB0Y, CubeTriangle3dDiagnosticDepth,
            CubeTriangle2dVertexB1X, CubeTriangle2dVertexB1Y, CubeTriangle3dDiagnosticDepth,
            CubeTriangle2dVertexB2X, CubeTriangle2dVertexB2Y, CubeTriangle3dDiagnosticDepth,
            lighterRed,
            lighterRed,
            lighterRed);
    }

    [[noreturn]] void FatalHalt(const char* message) {
        BootLog(message);
        PresentBootLogHistoryToDebugConsole();
        if (ActiveGsGlobal != nullptr) {
            gsKit_sync_flip(ActiveGsGlobal);
        }
        while (true) {
        }
    }

    [[noreturn]] void FatalHalt(const std::string& message) {
        FatalHalt(message.c_str());
    }

    struct Ps2TextureRecord {
        GSTEXTURE Texture {};
        helengine::ps2::Ps2NativeTextureLayout Layout {};
        void* Pixels = nullptr;
        int ClutWidth = 0;
        int ClutHeight = 0;
        bool Uploaded = false;
        /// Cooked alpha policy used when replacing RGBA32 pixels through the shared region-update contract.
        std::uint32_t AlphaMode = 0;
        /// Anonymous font atlases retain their historical unconverted coverage bytes.
        bool PreserveRawAlpha = false;
        std::size_t CpuPixelBytes = 0;
        std::size_t CpuClutBytes = 0;
        std::size_t VramPixelBytes = 0;
        std::size_t VramClutBytes = 0;
    };

    struct Ps2MemoryDiagnosticsSnapshot {
        long HeapUsedBytes = -1;
        long HeapFreeBytes = -1;
        std::size_t RuntimeTextureCount = 0;
        std::size_t FontTextureCount = 0;
        std::size_t UploadedTextureCount = 0;
        std::size_t CpuTextureBytes = 0;
        std::size_t VramTextureBytes = 0;
        int LoadedSceneCount = 0;
        int EntityCount = 0;
        int Drawable2DCount = 0;
        int Drawable3DCount = 0;
        int CameraCount = 0;
    };

    std::string BuildMemoryDiagnosticsLogLine(const Ps2MemoryDiagnosticsSnapshot& current, const Ps2MemoryDiagnosticsSnapshot* previous);

    std::unordered_map<const ::RuntimeTexture*, Ps2TextureRecord> TextureRecords;
    std::unordered_map<const ::FontAsset*, Ps2TextureRecord> FontTextureRecords;
    Ps2MemoryDiagnosticsSnapshot LastMemoryDiagnosticsSnapshot;

    std::size_t ResolveTextureRecordCpuBytes(const Ps2TextureRecord& record) {
        return record.CpuPixelBytes + record.CpuClutBytes;
    }

    std::size_t ResolveTextureRecordVramBytes(const Ps2TextureRecord& record) {
        return record.VramPixelBytes + record.VramClutBytes;
    }

    bool ShouldLogPhysicsWarmupUpdateCount(int updateCount) {
        switch (updateCount) {
            case 1:
            case 2:
            case 4:
            case 8:
            case 16:
            case 32:
            case 64:
            case 128:
            case 256:
            case 512:
            case 1024:
                return true;
            default:
                return false;
        }
    }

    Ps2MemoryDiagnosticsSnapshot CaptureMemoryDiagnosticsSnapshot(::Core* engineCore) {
        Ps2MemoryDiagnosticsSnapshot snapshot;

        const struct mallinfo heapInfo = mallinfo();
        snapshot.HeapUsedBytes = heapInfo.uordblks;
        snapshot.HeapFreeBytes = heapInfo.fordblks;
        snapshot.RuntimeTextureCount = TextureRecords.size();
        snapshot.FontTextureCount = FontTextureRecords.size();

        for (const auto& textureEntry : TextureRecords) {
            const Ps2TextureRecord& record = textureEntry.second;
            snapshot.CpuTextureBytes += ResolveTextureRecordCpuBytes(record);
            snapshot.VramTextureBytes += ResolveTextureRecordVramBytes(record);
            if (record.Uploaded) {
                snapshot.UploadedTextureCount += 1;
            }
        }

        for (const auto& fontTextureEntry : FontTextureRecords) {
            const Ps2TextureRecord& record = fontTextureEntry.second;
            snapshot.CpuTextureBytes += ResolveTextureRecordCpuBytes(record);
            snapshot.VramTextureBytes += ResolveTextureRecordVramBytes(record);
            if (record.Uploaded) {
                snapshot.UploadedTextureCount += 1;
            }
        }

        ::SceneManager* sceneManager = engineCore != nullptr ? engineCore->get_SceneManager() : nullptr;
        if (sceneManager != nullptr && sceneManager->get_LoadedScenes() != nullptr) {
            snapshot.LoadedSceneCount = sceneManager->get_LoadedScenes()->get_Count();
        }

        ::ObjectManager* objectManager = engineCore != nullptr ? engineCore->get_ObjectManager() : nullptr;
        if (objectManager != nullptr) {
            snapshot.EntityCount = objectManager->get_Entities() != nullptr ? objectManager->get_Entities()->get_Count() : 0;
            snapshot.Drawable2DCount = objectManager->get_Drawables2D() != nullptr ? objectManager->get_Drawables2D()->get_Count() : 0;
            snapshot.Drawable3DCount = objectManager->get_Drawables3D() != nullptr ? objectManager->get_Drawables3D()->get_Count() : 0;
            snapshot.CameraCount = objectManager->get_Cameras() != nullptr ? objectManager->get_Cameras()->get_Count() : 0;
        }

        return snapshot;
    }

    void HostLogLabeledMemoryDiagnostics(const char* label, ::Core* engineCore) {
        const Ps2MemoryDiagnosticsSnapshot snapshot = CaptureMemoryDiagnosticsSnapshot(engineCore);
        HostLogOnly(std::string("memory trace ") + label + " " + BuildMemoryDiagnosticsLogLine(snapshot, nullptr));
    }

    std::string FormatSignedDelta(long currentValue, long previousValue) {
        const long delta = currentValue - previousValue;
        if (delta > 0) {
            return "+" + std::to_string(delta);
        }

        return std::to_string(delta);
    }

    std::string FormatUnsignedDelta(std::size_t currentValue, std::size_t previousValue) {
        if (currentValue >= previousValue) {
            return "+" + std::to_string(currentValue - previousValue);
        }

        return "-" + std::to_string(previousValue - currentValue);
    }

    std::string BuildMemoryDiagnosticsLogLine(const Ps2MemoryDiagnosticsSnapshot& current, const Ps2MemoryDiagnosticsSnapshot* previous) {
        std::string message =
            "memory diag heapUsed="
            + std::to_string(current.HeapUsedBytes)
            + " heapFree="
            + std::to_string(current.HeapFreeBytes)
            + " rtTex="
            + std::to_string(current.RuntimeTextureCount)
            + " fontTex="
            + std::to_string(current.FontTextureCount)
            + " uploadedTex="
            + std::to_string(current.UploadedTextureCount)
            + " cpuTexBytes="
            + std::to_string(current.CpuTextureBytes)
            + " vramTexBytes="
            + std::to_string(current.VramTextureBytes)
            + " scenes="
            + std::to_string(current.LoadedSceneCount)
            + " ent="
            + std::to_string(current.EntityCount)
            + " d2="
            + std::to_string(current.Drawable2DCount)
            + " d3="
            + std::to_string(current.Drawable3DCount)
            + " cam="
            + std::to_string(current.CameraCount);

        if (previous != nullptr) {
            message +=
                " deltaHeapUsed="
                + FormatSignedDelta(current.HeapUsedBytes, previous->HeapUsedBytes)
                + " deltaHeapFree="
                + FormatSignedDelta(current.HeapFreeBytes, previous->HeapFreeBytes)
                + " deltaCpuTexBytes="
                + FormatUnsignedDelta(current.CpuTextureBytes, previous->CpuTextureBytes)
                + " deltaVramTexBytes="
                + FormatUnsignedDelta(current.VramTextureBytes, previous->VramTextureBytes)
                + " deltaUploadedTex="
                + FormatUnsignedDelta(current.UploadedTextureCount, previous->UploadedTextureCount);
        }

        return message;
    }

    void RecordMemoryDiagnosticsSample(::Core* engineCore, std::clock_t framePresentEndTicks) {
        if (!MemoryDiagnosticsFirstSampleCaptured) {
            LastMemoryDiagnosticsSnapshot = CaptureMemoryDiagnosticsSnapshot(engineCore);
            MemoryDiagnosticsFirstSampleTicks = framePresentEndTicks;
            MemoryDiagnosticsLastSampleTicks = framePresentEndTicks;
            MemoryDiagnosticsFirstSampleCaptured = true;
            MemoryDiagnosticsCapturedSampleCount = 1;
            HostLogOnly(BuildMemoryDiagnosticsLogLine(LastMemoryDiagnosticsSnapshot, nullptr));
            return;
        }

        if (MemoryDiagnosticsCapturedSampleCount >= MemoryDiagnosticsSparseSampleCount) {
            return;
        }

        const double secondsSinceLastSample = ResolveSecondsFromClockTicks(MemoryDiagnosticsLastSampleTicks, framePresentEndTicks);
        if (secondsSinceLastSample < MemoryDiagnosticsSparseSampleDelaySeconds) {
            return;
        }

        const Ps2MemoryDiagnosticsSnapshot currentSnapshot = CaptureMemoryDiagnosticsSnapshot(engineCore);
        HostLogOnly(BuildMemoryDiagnosticsLogLine(currentSnapshot, &LastMemoryDiagnosticsSnapshot));
        LastMemoryDiagnosticsSnapshot = currentSnapshot;
        MemoryDiagnosticsLastSampleTicks = framePresentEndTicks;
        MemoryDiagnosticsCapturedSampleCount += 1;
    }

    ::Ps2TexturePixelStorageMode ResolveLegacyTexturePixelStorageMode(::Ps2TextureFormat format) {
        if (format == ::Ps2TextureFormat::Rgba32) {
            return ::Ps2TexturePixelStorageMode::PsmCt32;
        } else if (format == ::Ps2TextureFormat::Indexed8) {
            return ::Ps2TexturePixelStorageMode::PsmT8;
        } else if (format == ::Ps2TextureFormat::Indexed4) {
            return ::Ps2TexturePixelStorageMode::PsmT4;
        }

        throw std::invalid_argument("Unsupported legacy PS2 texture format.");
    }

    uint64_t ReadPs2RuntimeAssetId(::BinaryReaderLE* reader) {
        if (reader == nullptr) {
            throw std::invalid_argument("PS2 texture asset reader was null.");
        }

        const uint64_t lower = reader->ReadUInt32();
        const uint64_t upper = reader->ReadUInt32();
        return lower | (upper << 32);
    }

    void ValidatePs2TextureAssetHeader(uint8_t endianness, uint8_t version, uint16_t formatId, uint16_t recordKind, uint16_t valueKind) {
        if (endianness != Ps2BinaryEndiannessLittleEndian) {
            throw std::invalid_argument("Unsupported PS2 texture asset binary endianness.");
        }
        if (version < Ps2BinaryHeaderLegacyVersion || version > Ps2BinaryHeaderCurrentVersion) {
            throw std::invalid_argument("Unsupported PS2 texture asset binary version.");
        }
        if (formatId != Ps2BinaryHeaderFormatId) {
            throw std::invalid_argument("Unsupported PS2 texture asset binary format id.");
        }
        if (recordKind != Ps2BinaryRecordKindAsset) {
            throw std::invalid_argument("Unsupported PS2 texture asset record kind.");
        }
        if (valueKind != Ps2BinaryValueKindTextureAsset) {
            throw std::invalid_argument("Unsupported PS2 texture asset value kind.");
        }
    }

    void ReleasePs2TextureAsset(::Ps2TextureAsset* asset);

    ::Ps2TextureAsset* DeserializePs2TextureAsset(::Stream* stream) {
        if (stream == nullptr) {
            throw std::invalid_argument("PS2 texture asset stream was null.");
        }

        ::BinaryReaderLE* reader = new ::BinaryReaderLE(stream, true);
        [[maybe_unused]] auto readerGuard = he_cpp_make_scope_exit([reader]() {
            if (reader != nullptr) {
                reader->Dispose();
                delete reader;
            }
        });

        if (reader->ReadByte() != static_cast<uint8_t>('H') ||
            reader->ReadByte() != static_cast<uint8_t>('E') ||
            reader->ReadByte() != static_cast<uint8_t>('L') ||
            reader->ReadByte() != static_cast<uint8_t>('E')) {
            throw std::invalid_argument("The PS2 texture asset payload did not start with the HELE header.");
        }

        const uint8_t endianness = reader->ReadByte();
        const uint8_t version = reader->ReadByte();
        const uint16_t formatId = reader->ReadUInt16();
        const uint16_t recordKind = reader->ReadUInt16();
        const uint16_t valueKind = reader->ReadUInt16();
        ValidatePs2TextureAssetHeader(endianness, version, formatId, recordKind, valueKind);

        ::Ps2TextureAsset* asset = new ::Ps2TextureAsset();
        [[maybe_unused]] auto textureAssetGuard = he_cpp_make_scope_exit([&asset]() {
            ReleasePs2TextureAsset(asset);
        });
        asset->set_Id(reader->ReadString());
        asset->set_RuntimeAssetId(version >= Ps2BinaryRuntimeAssetIdentityVersion ? ReadPs2RuntimeAssetId(reader) : 0ul);
        asset->Width = reader->ReadUInt16();
        asset->Height = reader->ReadUInt16();
        asset->Format = static_cast<::Ps2TextureFormat>(reader->ReadByte());
        if (version >= Ps2BinaryTextureStorageMetadataVersion) {
            asset->PixelStorageMode = static_cast<::Ps2TexturePixelStorageMode>(reader->ReadByte());
            asset->ClutPixelStorageMode = static_cast<::Ps2TexturePixelStorageMode>(reader->ReadByte());
        } else {
            asset->PixelStorageMode = ResolveLegacyTexturePixelStorageMode(asset->Format);
            asset->ClutPixelStorageMode = ::Ps2TexturePixelStorageMode::PsmCt32;
        }

        asset->AlphaMode = static_cast<::Ps2TextureAlphaMode>(reader->ReadByte());
        asset->PixelData = reader->ReadByteArray();
        asset->PaletteData = reader->ReadByteArray();
        helengine::ps2::Ps2NativeTextureLayout layout;
        if (!helengine::ps2::TryBuildNativeTextureLayout(static_cast<std::uint32_t>(asset->Format),
            static_cast<std::uint32_t>(asset->PixelStorageMode), static_cast<std::uint32_t>(asset->ClutPixelStorageMode),
            static_cast<std::uint32_t>(asset->AlphaMode), asset->Width, asset->Height,
            asset->PixelData == nullptr ? nullptr : asset->PixelData->Data, asset->PixelData == nullptr ? 0 : asset->PixelData->Length,
            asset->PaletteData == nullptr ? nullptr : asset->PaletteData->Data, asset->PaletteData == nullptr ? 0 : asset->PaletteData->Length, layout)) {
            throw std::invalid_argument("Invalid PS2 cooked native texture metadata or compact payload.");
        }
        ::Ps2TextureAsset* result = asset;
        asset = nullptr;
        return result;
    }

    void ReleaseOwnedByteArray(::Array<uint8_t>* bytes) {
        if (bytes != nullptr && bytes != ::Array<uint8_t>::Empty()) {
            delete bytes;
        }
    }

    void ReleasePs2TextureAsset(::Ps2TextureAsset* asset) {
        if (asset == nullptr) {
            return;
        }

        ReleaseOwnedByteArray(asset->PixelData);
        asset->PixelData = nullptr;
        ReleaseOwnedByteArray(asset->PaletteData);
        asset->PaletteData = nullptr;
        delete asset;
    }

    bool PopulateTextureRecordFromPs2TextureAsset(::Ps2TextureAsset* data, Ps2TextureRecord& record) {
        if (data == nullptr) return false;
        if (!helengine::ps2::PrepareNativeTexture(record.Texture, static_cast<std::uint32_t>(data->Format),
            static_cast<std::uint32_t>(data->PixelStorageMode), static_cast<std::uint32_t>(data->ClutPixelStorageMode),
            static_cast<std::uint32_t>(data->AlphaMode), data->Width, data->Height,
            data->PixelData == nullptr ? nullptr : data->PixelData->Data, data->PixelData == nullptr ? 0 : data->PixelData->Length,
            data->PaletteData == nullptr ? nullptr : data->PaletteData->Data, data->PaletteData == nullptr ? 0 : data->PaletteData->Length,
            record.Layout)) return false;
        record.Pixels = record.Texture.Mem;
        record.AlphaMode = static_cast<std::uint32_t>(data->AlphaMode);
        record.ClutWidth = record.Layout.ClutWidth;
        record.ClutHeight = record.Layout.ClutHeight;
        record.CpuPixelBytes = record.Layout.DmaPixelBytes;
        record.CpuClutBytes = record.Layout.DmaPaletteBytes;
        return true;
    }
    Ps2TextureRecord* ResolveFontTextureRecord(::FontAsset* font) {
        if (font == nullptr) {
            return nullptr;
        }

        ::RuntimeTexture* runtimeTexture = font->get_Texture();
        if (runtimeTexture != nullptr) {
            auto textureIt = TextureRecords.find(runtimeTexture);
            if (textureIt != TextureRecords.end()) {
                return &textureIt->second;
            }
        }

        const HeCppString cookedAtlasTextureRelativePath = font->get_CookedAtlasTextureRelativePath();
        if (cookedAtlasTextureRelativePath.is_null() || cookedAtlasTextureRelativePath.empty()) {
            return nullptr;
        }

        auto fontTextureIt = FontTextureRecords.find(font);
        if (fontTextureIt != FontTextureRecords.end()) {
            return &fontTextureIt->second;
        }

        ::Core* core = ::Core::get_Instance();
        if (core == nullptr || core->get_ContentManager() == nullptr) {
            return nullptr;
        }

        ::Stream* stream = core->get_ContentManager()->get_ContentStreamSource()->OpenRead(cookedAtlasTextureRelativePath);
        [[maybe_unused]] auto streamGuard = he_cpp_make_scope_exit([stream]() {
            if (stream != nullptr) {
                stream->Dispose();
                delete stream;
            }
        });
        ::Ps2TextureAsset* textureAsset = DeserializePs2TextureAsset(stream);
        [[maybe_unused]] auto textureAssetGuard = he_cpp_make_scope_exit([textureAsset]() {
            ReleasePs2TextureAsset(textureAsset);
        });
        Ps2TextureRecord record;
        if (!PopulateTextureRecordFromPs2TextureAsset(textureAsset, record)) {
            return nullptr;
        }

        auto insertedRecord = FontTextureRecords.emplace(font, record);
        return &insertedRecord.first->second;
    }

    void ReleaseTextureRecord(Ps2TextureRecord& record) {
        helengine::ps2::ReleaseNativeTexture(record.Texture);
        record.Texture.Vram = 0;
        record.Texture.VramClut = 0;
        record.Pixels = nullptr;
        record.ClutWidth = 0;
        record.ClutHeight = 0;
        record.Uploaded = false;
        record.CpuPixelBytes = 0;
        record.CpuClutBytes = 0;
        record.VramPixelBytes = 0;
        record.VramClutBytes = 0;
    }

    void InvalidateUploadedTextureRecords() {
        for (auto& textureEntry : TextureRecords) {
            Ps2TextureRecord& record = textureEntry.second;
            record.Texture.Vram = 0;
            record.Texture.VramClut = 0;
            record.Uploaded = false;
            record.VramPixelBytes = 0;
            record.VramClutBytes = 0;
        }

        for (auto& fontTextureEntry : FontTextureRecords) {
            Ps2TextureRecord& record = fontTextureEntry.second;
            record.Texture.Vram = 0;
            record.Texture.VramClut = 0;
            record.Uploaded = false;
            record.VramPixelBytes = 0;
            record.VramClutBytes = 0;
        }
    }

    void UploadVuOpaqueMicroProgram() {
        constexpr std::size_t Vu1MicroMemoryInstructionCount = 1024u;
        const std::uintptr_t untexturedProgramByteCount = reinterpret_cast<std::uintptr_t>(&Ps2OpaqueDraw3D_CodeEnd)
            - reinterpret_cast<std::uintptr_t>(&Ps2OpaqueDraw3D_CodeStart);
        const std::uintptr_t texturedProgramByteCount = reinterpret_cast<std::uintptr_t>(&Ps2OpaqueTexturedDraw3D_CodeEnd)
            - reinterpret_cast<std::uintptr_t>(&Ps2OpaqueTexturedDraw3D_CodeStart);
        const std::uintptr_t texturedPretransformedProgramByteCount = reinterpret_cast<std::uintptr_t>(&Ps2OpaqueTexturedPretransformedDraw3D_CodeEnd)
            - reinterpret_cast<std::uintptr_t>(&Ps2OpaqueTexturedPretransformedDraw3D_CodeStart);
        if ((untexturedProgramByteCount % 8u) != 0u
            || (texturedProgramByteCount % 8u) != 0u
            || (texturedPretransformedProgramByteCount % 8u) != 0u) {
            throw std::runtime_error("PS2 VU1 microprogram byte lengths must contain complete 64-bit instructions.");
        }

        const std::size_t untexturedProgramEndAddress = helengine::ps2::UntexturedMicroProgramAddress
            + static_cast<std::size_t>(untexturedProgramByteCount / 8u);
        const std::size_t texturedProgramEndAddress = helengine::ps2::TexturedMicroProgramAddress
            + static_cast<std::size_t>(texturedProgramByteCount / 8u);
        const std::size_t texturedPretransformedProgramEndAddress = helengine::ps2::TexturedPretransformedMicroProgramAddress
            + static_cast<std::size_t>(texturedPretransformedProgramByteCount / 8u);
        if (untexturedProgramEndAddress > helengine::ps2::TexturedMicroProgramAddress) {
            throw std::runtime_error("PS2 untextured VU1 microprogram overlaps the fast textured entry point.");
        } else if (texturedProgramEndAddress > helengine::ps2::TexturedPretransformedMicroProgramAddress) {
            throw std::runtime_error("PS2 fast textured VU1 microprogram overlaps the pretransformed textured entry point.");
        } else if (texturedPretransformedProgramEndAddress > Vu1MicroMemoryInstructionCount) {
            throw std::runtime_error("PS2 pretransformed textured VU1 microprogram exceeds VU1 micro memory.");
        }

        const u32 untexturedPacketSize = packet2_utils_get_packet_size_for_program(&Ps2OpaqueDraw3D_CodeStart, &Ps2OpaqueDraw3D_CodeEnd);
        const u32 texturedPacketSize = packet2_utils_get_packet_size_for_program(&Ps2OpaqueTexturedDraw3D_CodeStart, &Ps2OpaqueTexturedDraw3D_CodeEnd);
        const u32 texturedPretransformedPacketSize = packet2_utils_get_packet_size_for_program(&Ps2OpaqueTexturedPretransformedDraw3D_CodeStart, &Ps2OpaqueTexturedPretransformedDraw3D_CodeEnd);
        packet2_t* packet2 = packet2_create(untexturedPacketSize + texturedPacketSize + texturedPretransformedPacketSize + 1u, P2_TYPE_NORMAL, P2_MODE_CHAIN, 1);
        if (packet2 == nullptr) {
            throw std::runtime_error("Failed to allocate the PS2 VU1 microprogram upload packet.");
        }

        packet2_vif_add_micro_program(packet2, helengine::ps2::UntexturedMicroProgramAddress, &Ps2OpaqueDraw3D_CodeStart, &Ps2OpaqueDraw3D_CodeEnd);
        packet2_vif_add_micro_program(packet2, helengine::ps2::TexturedMicroProgramAddress, &Ps2OpaqueTexturedDraw3D_CodeStart, &Ps2OpaqueTexturedDraw3D_CodeEnd);
        packet2_vif_add_micro_program(packet2, helengine::ps2::TexturedPretransformedMicroProgramAddress, &Ps2OpaqueTexturedPretransformedDraw3D_CodeStart, &Ps2OpaqueTexturedPretransformedDraw3D_CodeEnd);
        packet2_utils_vu_add_end_tag(packet2);
        dma_channel_send_packet2(packet2, DMA_CHANNEL_VIF1, 1);
        dma_channel_wait(DMA_CHANNEL_VIF1, 0);
        packet2_free(packet2);
    }

    void InitializeVuOpaqueDoubleBuffer() {
        packet2_t* packet2 = packet2_create(1, P2_TYPE_NORMAL, P2_MODE_CHAIN, 1);
        // A zero offset pins TOPS at qword 8 for every dispatch: the fast textured program reads its
        // input from fixed address 8, so an alternating second buffer would feed it stale data, and
        // the per-dispatch VIF flush already serializes uploads against microprogram execution.
        packet2_utils_vu_add_double_buffer(packet2, 8, 0);
        packet2_utils_vu_add_end_tag(packet2);
        dma_channel_send_packet2(packet2, DMA_CHANNEL_VIF1, 1);
        dma_channel_wait(DMA_CHANNEL_VIF1, 0);
        packet2_free(packet2);
    }

    ::RuntimeSceneCatalog* BuildRuntimeSceneCatalogFromManifest() {
        std::size_t count = 0;
        const HERuntimeSceneCatalogEntry* manifestEntries = he_runtime_scene_catalog_entries(&count);
        if (manifestEntries == nullptr || count == 0) {
            return nullptr;
        }

        Array<::RuntimeSceneCatalogEntry*>* entries = new Array<::RuntimeSceneCatalogEntry*>(static_cast<int32_t>(count));
        for (int32_t index = 0; index < static_cast<int32_t>(count); index++) {
            const HERuntimeSceneCatalogEntry& manifestEntry = manifestEntries[index];
            (*entries)[index] = new ::RuntimeSceneCatalogEntry(manifestEntry.SceneId, manifestEntry.CookedRelativePath);
        }

        ::RuntimeSceneCatalog* catalog = new ::RuntimeSceneCatalog(entries);
        // The current Core catalog copies its borrowed inputs and their dependency arrays.
        // Release these temporary originals without claiming ownership of catalog copies.
        for (int32_t index = 0; index < static_cast<int32_t>(count); index++) {
            (*entries)[index]->Dispose();
            delete (*entries)[index];
        }
        delete entries;
        return catalog;
    }

    ::StandardPlatformInputConfiguration* BuildStandardPlatformInputConfigurationFromManifest() {
        std::size_t count = 0;
        const HERuntimeStandardPlatformActionEntry* manifestEntries = he_runtime_standard_platform_action_entries(&count);
        if (manifestEntries == nullptr || count == 0) {
            return ::StandardPlatformInputConfiguration::get_Empty();
        }

        List<::StandardPlatformActionBinding*>* bindings = new List<::StandardPlatformActionBinding*>(static_cast<int32_t>(count));
        for (int32_t index = 0; index < static_cast<int32_t>(count); index++) {
            const HERuntimeStandardPlatformActionEntry& manifestEntry = manifestEntries[index];
            bindings->AddOwned(new ::StandardPlatformActionBinding(
                static_cast<::StandardPlatformAction>(manifestEntry.ActionId),
                ::InputControlId(
                    static_cast<::InputDeviceKind>(manifestEntry.DeviceKind),
                    static_cast<::InputControlKind>(manifestEntry.ControlKind),
                    manifestEntry.DeviceIndex,
                    manifestEntry.ControlIndex)));
        }

        return new ::StandardPlatformInputConfiguration(bindings);
    }

    std::string ResolveStartupSceneIdFromManifest() {
        const char* startupScenePhysicalPath = he_get_runtime_ps2_startup_scene_path();
        if (startupScenePhysicalPath == nullptr || startupScenePhysicalPath[0] == '\0') {
            throw std::runtime_error("The packaged PS2 export did not publish one startup scene path.");
        }

        std::size_t count = 0;
        const HERuntimeSceneCatalogEntry* manifestEntries = he_runtime_scene_catalog_entries(&count);
        if (manifestEntries == nullptr || count == 0) {
            throw std::runtime_error("The packaged PS2 export did not publish one runtime scene catalog.");
        }

        for (std::size_t index = 0; index < count; index++) {
            const HERuntimeSceneCatalogEntry& manifestEntry = manifestEntries[index];
            if (manifestEntry.SceneId == nullptr || manifestEntry.CookedRelativePath == nullptr) {
                continue;
            }

            if (std::strcmp(manifestEntry.CookedRelativePath, startupScenePhysicalPath) == 0) {
                return manifestEntry.SceneId;
            }
        }

        throw std::runtime_error("The startup scene path was not found in the runtime scene catalog manifest.");
    }

    bool EnsureTextureUploaded(Ps2TextureRecord& record) {
#if HE_PS2_MENU_BENCHMARK
        FrameTimingPlaybackProfile.Count(helengine::ps2::Ps2PlaybackCounter::ResidentTextureChecks);
#endif
        if (record.Uploaded) return true;
        if (!helengine::ps2::UploadNativeTexture(ActiveGsGlobal, record.Texture, record.Layout)) {
            BootLog("render2d native texture upload failed: insufficient page-aligned GS VRAM.");
            return false;
        }
        record.VramPixelBytes = record.Layout.VramPixelBytes;
        record.VramClutBytes = record.Layout.VramPaletteBytes;
        record.Uploaded = true;
#if HE_PS2_MENU_BENCHMARK
        FrameTimingPlaybackProfile.Count(helengine::ps2::Ps2PlaybackCounter::UploadedTextures);
        FrameTimingPlaybackProfile.Count(helengine::ps2::Ps2PlaybackCounter::UploadBytes,
            static_cast<uint64_t>(record.Layout.DmaPixelBytes) + record.Layout.DmaPaletteBytes);
#endif
        return true;
    }
    u64 ResolveSpriteRgba(const ::byte4& color) {
        const u8 alpha = static_cast<u8>(std::min(static_cast<int>(color.W), 0x80));
        return GS_SETREG_RGBAQ(color.X, color.Y, color.Z, alpha, 0x00);
    }

    u8 ResolveTexturedSpriteColorComponent(u8 component) {
        return helengine::ps2::Ps2TexturedQuadMath::ResolveColor(component);
    }

    u64 ResolveTexturedSpriteRgba(const ::byte4& color) {
        const u8 red = ResolveTexturedSpriteColorComponent(color.X);
        const u8 green = ResolveTexturedSpriteColorComponent(color.Y);
        const u8 blue = ResolveTexturedSpriteColorComponent(color.Z);
        const u8 alpha = ResolveTexturedSpriteColorComponent(color.W);
        return GS_SETREG_RGBAQ(red, green, blue, alpha, 0x00);
    }

    bool TryClipQuadToRect(const ::float4& clipRect, ::float4& bounds, ::float4& sourceRect) {
        // This standalone GS playback helper has a tested primitive-f32 contract.
        float boundsX = static_cast<float>(bounds.X);
        float boundsY = static_cast<float>(bounds.Y);
        float width = static_cast<float>(bounds.Z);
        float height = static_cast<float>(bounds.W);
        float sourceX = static_cast<float>(sourceRect.X);
        float sourceY = static_cast<float>(sourceRect.Y);
        float sourceWidth = static_cast<float>(sourceRect.Z);
        float sourceHeight = static_cast<float>(sourceRect.W);
        if (!helengine::ps2::Ps2TexturedQuadMath::TryClip(
            static_cast<float>(clipRect.X), static_cast<float>(clipRect.Y),
            static_cast<float>(clipRect.Z), static_cast<float>(clipRect.W),
            boundsX, boundsY, width, height, sourceX, sourceY, sourceWidth, sourceHeight)) {
            return false;
        }
        bounds = ::float4(boundsX, boundsY, width, height);
        sourceRect = ::float4(sourceX, sourceY, sourceWidth, sourceHeight);
        return true;
    }

    class Ps2RenderManager2D final : public RenderManager2D {
    public:
        Ps2RenderManager2D()
            : CommandListBuilder(new ::RenderCommandListBuilder2D()),
              TexturedQuadAlphaStateActive(false),
              GlyphBatchTexture(nullptr),
              GlyphBatchTextureRecord(nullptr),
              StaticGlyphCommandList(nullptr),
              StaticGlyphCommandListVersion(-1),
              StaticGlyphTexture(nullptr),
              IsDisposed(false),
              IsSceneInvalidationSubscribed(false) {
#if HE_PS2_BENCHMARK_TRACE
            CommandListBuilder->SetCpuProfileSink(&BenchmarkSink());
#endif
#if HE_PS2_MENU_BENCHMARK
            CommandListBuilder->SetCpuProfileSink(&FrameTimingCommandProfileSink);
            FrameTimingCommandListBuilder = CommandListBuilder;
#endif
        }

        ~Ps2RenderManager2D() override {
            Dispose();
            delete CommandListBuilder;
        }

        /// Configures only the existing owned builder, before any authored scene is materialized.
        void ConfigureTextCommandReuse(int32_t metadataBudgetBytes, ::SceneManager* sceneManager) {
            if (metadataBudgetBytes < 0 || sceneManager == nullptr || IsDisposed) {
                throw std::invalid_argument("PS2 text command reuse requires a nonnegative budget and a live scene manager and renderer.");
            }
            if (IsSceneInvalidationSubscribed) {
                sceneManager->SceneUnloading -= ::Event::Bind(this, &Ps2RenderManager2D::HandleSceneUnloading);
                IsSceneInvalidationSubscribed = false;
            }
            CommandListBuilder->SetTextCommandReuseMemoryBudgetBytes(metadataBudgetBytes);
            if (metadataBudgetBytes > 0 && CommandListBuilder->get_TextCommandReuseMetadataCapacityBytes() > 0) {
                sceneManager->SceneUnloading += ::Event::Bind(this, &Ps2RenderManager2D::HandleSceneUnloading);
                IsSceneInvalidationSubscribed = true;
            }
#if HE_PS2_MENU_BENCHMARK
            FrameTimingTextCommandReuseBudgetBytes = metadataBudgetBytes;
#endif
        }

        /// Drops borrowed scene, font and texture references before their owner can release them.
        void InvalidateTextCommandReuse() {
            if (!IsDisposed) {
                CommandListBuilder->InvalidateTextCommandReuse();
            }
            StaticGlyphVertices.clear();
            StaticGlyphCommandList = nullptr;
            StaticGlyphCommandListVersion = -1;
            StaticGlyphTexture = nullptr;
            GlyphBatchVertices.clear();
            GlyphBatchTexture = nullptr;
            GlyphBatchTextureRecord = nullptr;
        }

        /// Unsubscribes while Core's manager is alive and releases the builder once before renderer resources.
        void Dispose() override {
            if (IsDisposed) { return; }
            if (IsSceneInvalidationSubscribed) {
                ::Core* core = ::Core::get_Instance();
                if (core != nullptr && core->get_SceneManager() != nullptr) {
                    core->get_SceneManager()->SceneUnloading -= ::Event::Bind(this, &Ps2RenderManager2D::HandleSceneUnloading);
                }
                IsSceneInvalidationSubscribed = false;
            }
            InvalidateTextCommandReuse();
            IsDisposed = true;
#if HE_PS2_MENU_BENCHMARK
            FrameTimingCommandListBuilder = nullptr;
#endif
            CommandListBuilder->Dispose();
            RenderManager2D::Dispose();
        }

        RuntimeTexture* BuildTextureFromRaw(TextureAsset* data) override {
            BootLog(std::string("render2d build raw texture begin id=") + (data != nullptr ? data->get_Id() : std::string("null")));
            RuntimeTexture* texture = new RuntimeTexture();
            if (data != nullptr) {
                texture->set_Id(data->get_Id());
                texture->set_Width(static_cast<int32_t>(data->Width));
                texture->set_Height(static_cast<int32_t>(data->Height));
                if (data->Colors != nullptr && data->Colors->Length > 0) {
                    Ps2TextureRecord record;
                    if (!helengine::ps2::TryBuildNativeTextureStorage(0, data->Width, data->Height, record.Layout)
                        || data->Colors->Length != static_cast<int32_t>(record.Layout.PixelBytes)) {
                        delete texture;
                        throw std::invalid_argument("PS2 anonymous RGBA texture must have an exact native pixel payload.");
                    }
                    // Anonymous font atlas alpha remains the supplied coverage; this path is not a cooked GS asset.
                    record.PreserveRawAlpha = true;
                    record.Layout.TexA = 128u | (std::uint64_t(128) << 32);
                    record.Texture.Width = data->Width;
                    record.Texture.Height = data->Height;
                    record.Texture.PSM = GS_PSM_CT32;
                    record.Texture.ClutPSM = GS_PSM_CT32;
                    record.Texture.TBW = record.Layout.BufferWidth64;
                    record.Texture.Filter = GS_FILTER_NEAREST;
                    record.Texture.ClutStorageMode = GS_CLUT_STORAGE_CSM1;
                    record.Texture.Mem = static_cast<u32*>(memalign(128, record.Layout.DmaPixelBytes));
                    if (record.Texture.Mem != nullptr) {
                        std::memset(record.Texture.Mem, 0, record.Layout.DmaPixelBytes);
                        std::memcpy(record.Texture.Mem, data->Colors->Data, record.Layout.PixelBytes);
                        record.Pixels = record.Texture.Mem;
                        record.CpuPixelBytes = record.Layout.DmaPixelBytes;
                        TextureRecords.emplace(texture, record);
                    }
                }
            }

            BootLog(std::string("render2d build raw texture end id=") + (texture != nullptr ? texture->get_Id() : std::string("null")));
            return texture;
        }

        RuntimeTexture* BuildTextureFromCooked(HeCppString cookedAssetPath, IContentStreamSource* contentStreamSource) override {
            (void)contentStreamSource;
            if (cookedAssetPath.is_null() || cookedAssetPath.empty()) {
                throw std::invalid_argument("PS2 cooked texture path is required.");
            }

            BootLog(std::string("render2d build cooked texture begin path=") + cookedAssetPath);
            const std::string resolvedCookedAssetPath = ResolvePs2CookedAssetOpenPath(cookedAssetPath.raw());
            if (resolvedCookedAssetPath != cookedAssetPath) {
                BootLog(
                    std::string("render2d build cooked texture resolved path=")
                    + resolvedCookedAssetPath
                    + " logical="
                    + cookedAssetPath);
            }
            const std::clock_t totalStartTicks = std::clock();
            ::Array<uint8_t>* bufferedBytes = nullptr;
            [[maybe_unused]] auto bufferedBytesGuard = he_cpp_make_scope_exit([&bufferedBytes]() {
                BootLog("render2d build cooked texture buffered bytes cleanup begin");
                delete bufferedBytes;
                BootLog("render2d build cooked texture buffered bytes cleanup end");
            });
            std::clock_t deserializeStartTicks = 0;
            if (IsPs2DiscRuntimePath(resolvedCookedAssetPath)) {
                double openMilliseconds = 0.0;
                double readMilliseconds = 0.0;
                bufferedBytes = ReadPs2DiscFileBytes(resolvedCookedAssetPath, openMilliseconds, readMilliseconds);
                CookedTextureOpenMilliseconds += openMilliseconds;
                BootLog(
                    std::string("render2d build cooked texture open ms=")
                    + std::to_string(openMilliseconds)
                    + "ms path="
                    + resolvedCookedAssetPath);
                CookedTextureBufferedReadMilliseconds += readMilliseconds;
                BootLog(
                    std::string("render2d build cooked texture buffered read ms=")
                    + std::to_string(readMilliseconds)
                    + "ms path="
                    + resolvedCookedAssetPath);
                deserializeStartTicks = std::clock();
            } else {
                const std::clock_t openStartTicks = totalStartTicks;
                ::FileStream* stream = ::File::OpenRead(resolvedCookedAssetPath);
                [[maybe_unused]] auto streamGuard = he_cpp_make_scope_exit([stream]() {
                    if (stream != nullptr) {
                        stream->Dispose();
                    }
                });
                const std::clock_t openEndTicks = std::clock();
                CookedTextureOpenMilliseconds += ResolveMillisecondsFromClockTicks(openStartTicks, openEndTicks);
                BootLog(
                    std::string("render2d build cooked texture open ms=")
                    + FormatMillisecondsFromClockTicks(openStartTicks, openEndTicks)
                    + " path="
                    + resolvedCookedAssetPath);
                ::Stream* readStream = stream;
                const std::clock_t bufferedReadStartTicks = openEndTicks;
                const std::size_t streamLength = readStream->Seek(0, ::SeekOrigin::End);
                readStream->Seek(0, ::SeekOrigin::Begin);
                if (streamLength > static_cast<std::size_t>(std::numeric_limits<int32_t>::max())) {
                    throw std::invalid_argument("PS2 cooked texture payload exceeds buffered runtime limits.");
                }

                bufferedBytes = new ::Array<uint8_t>(static_cast<int32_t>(streamLength));
                std::size_t bufferedOffset = 0;
                while (bufferedOffset < streamLength) {
                    const std::size_t bytesRead = readStream->Read(
                        bufferedBytes,
                        bufferedOffset,
                        streamLength - bufferedOffset);
                    if (bytesRead == 0) {
                        throw std::invalid_argument("PS2 cooked texture payload read ended before the full asset was buffered.");
                    }

                    bufferedOffset += bytesRead;
                }

                const std::clock_t bufferedReadEndTicks = std::clock();
                CookedTextureBufferedReadMilliseconds += ResolveMillisecondsFromClockTicks(bufferedReadStartTicks, bufferedReadEndTicks);
                BootLog(
                    std::string("render2d build cooked texture buffered read ms=")
                    + FormatMillisecondsFromClockTicks(bufferedReadStartTicks, bufferedReadEndTicks)
                    + " path="
                    + resolvedCookedAssetPath);
                deserializeStartTicks = bufferedReadEndTicks;
            }
            ::MemoryStream* bufferedStream = new ::MemoryStream(bufferedBytes, false);
            [[maybe_unused]] auto bufferedStreamGuard = he_cpp_make_scope_exit([bufferedStream]() {
                BootLog("render2d build cooked texture buffered stream cleanup begin");
                if (bufferedStream != nullptr) {
                    bufferedStream->Dispose();
                    delete bufferedStream;
                }
                BootLog("render2d build cooked texture buffered stream cleanup end");
            });
            ::Ps2TextureAsset* textureAsset = DeserializePs2TextureAsset(bufferedStream);
            [[maybe_unused]] auto textureAssetGuard = he_cpp_make_scope_exit([textureAsset]() {
                BootLog("render2d build cooked texture asset cleanup begin");
                ReleasePs2TextureAsset(textureAsset);
                BootLog("render2d build cooked texture asset cleanup end");
            });
            const std::clock_t deserializeEndTicks = std::clock();
            CookedTextureDeserializeMilliseconds += ResolveMillisecondsFromClockTicks(deserializeStartTicks, deserializeEndTicks);
            BootLog(
                std::string("render2d build cooked texture deserialize ms=")
                + FormatMillisecondsFromClockTicks(deserializeStartTicks, deserializeEndTicks)
                + " path="
                + resolvedCookedAssetPath);
            const std::clock_t populateStartTicks = deserializeEndTicks;
            Ps2TextureRecord record;
            if (!PopulateTextureRecordFromPs2TextureAsset(textureAsset, record)) {
                throw std::invalid_argument("PS2 cooked texture payload did not deserialize as a usable Ps2TextureAsset.");
            }
            const std::clock_t populateEndTicks = std::clock();
            CookedTexturePopulateMilliseconds += ResolveMillisecondsFromClockTicks(populateStartTicks, populateEndTicks);
            BootLog(
                std::string("render2d build cooked texture populate ms=")
                + FormatMillisecondsFromClockTicks(populateStartTicks, populateEndTicks)
                + " path="
                + resolvedCookedAssetPath);

            const std::clock_t runtimeTextureCreateStartTicks = populateEndTicks;
            RuntimeTexture* runtimeTexture = new RuntimeTexture();
            runtimeTexture->set_Id(textureAsset != nullptr ? textureAsset->get_Id() : std::string());
            runtimeTexture->set_Width(record.Texture.Width);
            runtimeTexture->set_Height(record.Texture.Height);
            TextureRecords.emplace(runtimeTexture, record);
            const std::clock_t runtimeTextureCreateEndTicks = std::clock();
            CookedTextureRuntimeTextureCreateMilliseconds += ResolveMillisecondsFromClockTicks(runtimeTextureCreateStartTicks, runtimeTextureCreateEndTicks);
            BootLog(
                std::string("render2d build cooked texture runtime texture create ms=")
                + FormatMillisecondsFromClockTicks(runtimeTextureCreateStartTicks, runtimeTextureCreateEndTicks)
                + " path="
                + resolvedCookedAssetPath);
            BootLog(
                std::string("render2d build cooked texture total ms=")
                + FormatMillisecondsFromClockTicks(totalStartTicks, runtimeTextureCreateEndTicks)
                + " path="
                + resolvedCookedAssetPath);
            BootLog(std::string("render2d build cooked texture end path=") + resolvedCookedAssetPath);
            return runtimeTexture;
        }

        /// Updates retained CT32 pixels and, if already resident, replaces their bytes in the same GS allocation.
        void UpdateTextureRegionCore(RuntimeTexture* texture, int32_t x, int32_t y, int32_t width, int32_t height,
            ::Array<uint8_t>* rgba8, int32_t sourceRowPitch) override {
            const auto found = TextureRecords.find(texture);
            if (found == TextureRecords.end() || rgba8 == nullptr || rgba8->Length < 0) {
                throw std::invalid_argument("PS2 texture region update requires a known texture and retained RGBA source.");
            }
            Ps2TextureRecord& record = found->second;
            if (!helengine::ps2::PatchNativeRgba32Region(record.Layout, static_cast<std::uint8_t*>(record.Pixels),
                record.CpuPixelBytes, record.AlphaMode, record.PreserveRawAlpha, x, y, width, height,
                rgba8->Data, static_cast<std::size_t>(rgba8->Length), sourceRowPitch)) {
                throw std::invalid_argument("PS2 RGBA region update requires retained CT32 pixels, valid bounds and source stride.");
            }
            if (record.Uploaded && !helengine::ps2::ReuploadNativeTexture(ActiveGsGlobal, record.Texture, record.Layout)) {
                throw std::runtime_error("PS2 updated CT32 pixels could not be reuploaded to their existing GS allocation.");
            }
        }

        void ReleaseTexture(RuntimeTexture* texture) override {
            if (texture == nullptr) {
                throw std::invalid_argument("PS2 runtime texture release requires one texture.");
            }

            InvalidateTextCommandReuse();

            if (texture == StaticGlyphTexture) {
                StaticGlyphVertices.clear();
                StaticGlyphCommandList = nullptr;
                StaticGlyphCommandListVersion = -1;
                StaticGlyphTexture = nullptr;
            }

            auto textureIt = TextureRecords.find(texture);
            if (textureIt != TextureRecords.end()) {
                ReleaseTextureRecord(textureIt->second);
                TextureRecords.erase(textureIt);
            }

            RenderManager2D::ReleaseTexture(texture);
        }

        void ReleaseFont(FontAsset* font) override {
            if (font == nullptr) {
                throw std::invalid_argument("PS2 font release requires one font.");
            }

            InvalidateTextCommandReuse();

            auto fontTextureIt = FontTextureRecords.find(font);
            if (fontTextureIt != FontTextureRecords.end()) {
                ReleaseTextureRecord(fontTextureIt->second);
                FontTextureRecords.erase(fontTextureIt);
            }

            RenderManager2D::ReleaseFont(font);
        }

        void FlushReleasedTextures() override {
            InvalidateTextCommandReuse();
            if (ActiveGsGlobal == 0) {
                return;
            }

            gsKit_vram_clear(ActiveGsGlobal);
            InvalidateUploadedTextureRecords();
        }

        void Draw() override {
            if (ActiveGsGlobal == 0) {
                return;
            }

            LastRender2dCommandBuildMilliseconds = 0.0;
            LastRender2dCommandPlaybackMilliseconds = 0.0;

            ::Core* core = ::Core::get_Instance();
            if (core == nullptr || core->get_ObjectManager() == nullptr) {
                return;
            }

            List<::ICamera*>* cameras = core->get_ObjectManager()->get_Cameras();
            const int32_t cameraCount = cameras == nullptr ? 0 : cameras->get_Count();

            std::vector<::float4> clipStack;
            for (int32_t cameraIndex = 0; cameraIndex < cameraCount; cameraIndex++) {
                ::ICamera* camera = (*cameras)[cameraIndex];
                if (camera == nullptr || camera->get_RenderQueue2D() == nullptr) {
                    continue;
                }

                const std::clock_t commandBuildStartTicks = std::clock();
                ::RenderCommandList2D* commandList = CommandListBuilder->Build(camera->get_RenderQueue2D());
                const std::clock_t commandBuildEndTicks = std::clock();
                LastRender2dCommandBuildMilliseconds += ResolveMillisecondsFromClockTicks(commandBuildStartTicks, commandBuildEndTicks);
                if (commandList == nullptr) {
                    continue;
                }

                if (!LoggedFirst2dCommandTrace) {
                    BootLog(
                        std::string("draw2d command list begin count=")
                        + std::to_string(commandList->get_Count())
                        + " cameraIndex="
                        + std::to_string(cameraIndex)
                        + " sceneId="
                        + (Pending2dCommandTraceSceneId.empty() ? std::string("unknown") : Pending2dCommandTraceSceneId));
                    const int32_t commandTraceCount = std::min(commandList->get_Count(), static_cast<int32_t>(16));
                    for (int32_t commandIndex = 0; commandIndex < commandTraceCount; commandIndex++) {
                        const ::RenderCommand2DType tracedCommandType = commandList->GetCommandType(commandIndex);
                        std::string commandTrace = std::string("draw2d command ")
                            + std::to_string(commandIndex)
                            + " type="
                            + ResolveRenderCommand2DTypeName(tracedCommandType);
                        if (tracedCommandType == ::RenderCommand2DType::ClipPush) {
                            commandTrace += " clip=" + FormatFloat4(commandList->GetClipPushRect(commandList->GetClipPushPayloadIndex(commandIndex)));
                        } else if (tracedCommandType == ::RenderCommand2DType::TexturedQuad) {
                            const int32_t payloadIndex = commandList->GetTexturedQuadPayloadIndex(commandIndex);
                            const auto geometry = commandList->GetTexturedQuadGeometry(payloadIndex);
                            commandTrace += " topEdge=" + FormatFloat4(::float4(geometry.TopLeft.X, geometry.TopLeft.Y, geometry.TopRight.X, geometry.TopRight.Y));
                            commandTrace += " bottomEdge=" + FormatFloat4(::float4(geometry.BottomLeft.X, geometry.BottomLeft.Y, geometry.BottomRight.X, geometry.BottomRight.Y));
                            commandTrace += " src=" + FormatFloat4(commandList->GetTexturedQuadSourceRect(payloadIndex));
                            commandTrace += " color=" + FormatByte4(commandList->GetTexturedQuadColor(payloadIndex));
                            ::RuntimeTexture* tracedTexture = commandList->GetTexturedQuadTexture(payloadIndex);
                            commandTrace += " texId=" + (tracedTexture != nullptr ? tracedTexture->get_Id().raw() : std::string("null"));
                        } else if (tracedCommandType == ::RenderCommand2DType::GlyphQuad) {
                            const int32_t payloadIndex = commandList->GetGlyphQuadPayloadIndex(commandIndex);
                            commandTrace += " bounds=" + FormatFloat4(commandList->GetGlyphQuadBounds(payloadIndex));
                            commandTrace += " src=" + FormatFloat4(commandList->GetGlyphQuadSourceRect(payloadIndex));
                            commandTrace += " color=" + FormatByte4(commandList->GetGlyphQuadColor(payloadIndex));
                            ::RuntimeTexture* tracedTexture = commandList->GetGlyphQuadTexture(payloadIndex);
                            commandTrace += " texId=" + (tracedTexture != nullptr ? tracedTexture->get_Id().raw() : std::string("null"));
                        } else if (tracedCommandType == ::RenderCommand2DType::RoundedRect) {
                            const int32_t payloadIndex = commandList->GetRoundedRectPayloadIndex(commandIndex);
                            commandTrace += " bounds=" + FormatFloat4(commandList->GetRoundedRectBounds(payloadIndex));
                        }

                        BootLog(commandTrace);
                    }
                    LoggedFirst2dCommandTrace = true;
                    Pending2dCommandTraceSceneId.clear();
                }

                const std::clock_t commandPlaybackStartTicks = std::clock();
#if HE_PS2_MENU_BENCHMARK
                FrameTimingPlaybackProfile.BeginPlayback();
                FrameTimingPlaybackProfile.SelectStage(helengine::ps2::Ps2PlaybackStage::StaticGlyphFastPath);
#endif
                if (TryDrawStaticGlyphCommandList(commandList)) {
#if HE_PS2_MENU_BENCHMARK
                    FrameTimingPlaybackProfile.EndPlayback();
#endif
                    const std::clock_t commandPlaybackEndTicks = std::clock();
                    LastRender2dCommandPlaybackMilliseconds += ResolveMillisecondsFromClockTicks(commandPlaybackStartTicks, commandPlaybackEndTicks);
                    continue;
                }

#if HE_PS2_MENU_BENCHMARK
                // A failed static probe stays in the outer residual, never in a glyph-run span.
                FrameTimingPlaybackProfile.DiscardStage();
#endif
                clipStack.clear();
                for (int32_t commandIndex = 0; commandIndex < commandList->get_Count(); commandIndex++) {
                    const ::RenderCommand2DType commandType = commandList->GetCommandType(commandIndex);
#if HE_PS2_MENU_BENCHMARK
                    // Selecting the same category performs no clock read: adjacent glyphs form one run.
                    if (commandType == ::RenderCommand2DType::GlyphQuad) {
                        FrameTimingPlaybackProfile.SelectStage(clipStack.empty()
                            ? helengine::ps2::Ps2PlaybackStage::UnclippedGlyphRun
                            : helengine::ps2::Ps2PlaybackStage::ClippedGlyphRun);
                        if (!clipStack.empty()) {
                            FrameTimingPlaybackProfile.Count(helengine::ps2::Ps2PlaybackCounter::ClippedGlyphQuads);
                        }
                    } else if (commandType == ::RenderCommand2DType::TexturedQuad) {
                        FrameTimingPlaybackProfile.SelectStage(helengine::ps2::Ps2PlaybackStage::SpriteQuad);
                        FrameTimingPlaybackProfile.Count(helengine::ps2::Ps2PlaybackCounter::SpriteQuads);
                    } else if (commandType == ::RenderCommand2DType::RoundedRect) {
                        FrameTimingPlaybackProfile.SelectStage(helengine::ps2::Ps2PlaybackStage::SolidRect);
                        FrameTimingPlaybackProfile.Count(helengine::ps2::Ps2PlaybackCounter::SolidRects);
                    } else if (commandType == ::RenderCommand2DType::ClipPush || commandType == ::RenderCommand2DType::ClipPop) {
                        FrameTimingPlaybackProfile.SelectStage(helengine::ps2::Ps2PlaybackStage::ClipTransition);
                        FrameTimingPlaybackProfile.Count(helengine::ps2::Ps2PlaybackCounter::ClipCommands);
                    }
#endif
                    if (EnableDraw2dExecutionDiagnostics && !Draw2dExecutionDiagnosticsCompleted) {
                        ActiveDraw2dDiagnosticCommandIndex = commandIndex;
                        BootLog(
                            std::string("draw2d exec begin index=")
                            + std::to_string(commandIndex)
                            + " type="
                            + ResolveRenderCommand2DTypeName(commandType)
                            + " clipDepth="
                            + std::to_string(clipStack.size()));
                    }

                    if (commandType == ::RenderCommand2DType::ClipPush) {
                        FlushGlyphBatch();
                        clipStack.push_back(commandList->GetClipPushRect(commandList->GetClipPushPayloadIndex(commandIndex)));
                    } else if (commandType == ::RenderCommand2DType::ClipPop) {
                        FlushGlyphBatch();
                        if (!clipStack.empty()) {
                            clipStack.pop_back();
                        }
                    } else if (commandType == ::RenderCommand2DType::TexturedQuad) {
                        FlushGlyphBatch();
                        const int32_t payloadIndex = commandList->GetTexturedQuadPayloadIndex(commandIndex);
                        DrawTexturedQuad(
                            commandList->GetTexturedQuadTexture(payloadIndex),
                            commandList->GetTexturedQuadGeometry(payloadIndex),
                            commandList->GetTexturedQuadSourceRect(payloadIndex),
                            commandList->GetTexturedQuadColor(payloadIndex),
                            clipStack.empty() ? nullptr : &clipStack.back());
                    } else if (commandType == ::RenderCommand2DType::GlyphQuad) {
                        if (EnableGlyphQuadDrawSkipDiagnostics) {
                            continue;
                        }
                        const int32_t payloadIndex = commandList->GetGlyphQuadPayloadIndex(commandIndex);
                        if (clipStack.empty()) {
                            AppendGlyphQuadToBatch(
                                commandList->GetGlyphQuadTexture(payloadIndex),
                                commandList->GetGlyphQuadBounds(payloadIndex),
                                commandList->GetGlyphQuadSourceRect(payloadIndex),
                                commandList->GetGlyphQuadColor(payloadIndex));
                        } else {
                            AppendGlyphQuadToBatch(
                                commandList->GetGlyphQuadTexture(payloadIndex),
                                commandList->GetGlyphQuadBounds(payloadIndex),
                                commandList->GetGlyphQuadSourceRect(payloadIndex),
                                commandList->GetGlyphQuadColor(payloadIndex),
                                &clipStack.back());
                        }
                    } else if (commandType == ::RenderCommand2DType::RoundedRect) {
                        FlushGlyphBatch();
                        if (EnableRoundedRectDrawSkipDiagnostics) {
                            continue;
                        }
                        const int32_t payloadIndex = commandList->GetRoundedRectPayloadIndex(commandIndex);
                        DrawSolidQuad(
                            commandList->GetRoundedRectBounds(payloadIndex),
                            commandList->GetRoundedRectFillColor(payloadIndex),
                            clipStack.empty() ? nullptr : &clipStack.back());
                    }

                    if (EnableDraw2dExecutionDiagnostics && !Draw2dExecutionDiagnosticsCompleted) {
                        BootLog(
                            std::string("draw2d exec end index=")
                            + std::to_string(commandIndex)
                            + " type="
                            + ResolveRenderCommand2DTypeName(commandType)
                            + " clipDepth="
                            + std::to_string(clipStack.size()));
                        ActiveDraw2dDiagnosticCommandIndex = -1;
                    }
                }

#if HE_PS2_MENU_BENCHMARK
                FrameTimingPlaybackProfile.SelectStage(helengine::ps2::Ps2PlaybackStage::FinalGlyphFlush);
#endif
                FlushGlyphBatch();
#if HE_PS2_MENU_BENCHMARK
                FrameTimingPlaybackProfile.EndPlayback();
#endif
                const std::clock_t commandPlaybackEndTicks = std::clock();
                LastRender2dCommandPlaybackMilliseconds += ResolveMillisecondsFromClockTicks(commandPlaybackStartTicks, commandPlaybackEndTicks);
            }

            // This list is already in physical GS pixels and is consumed before present. No
            // camera clip stack or retained static-text command cache applies to this pass.
            ::RenderCommandList2D* indicator = BuildDebugBuildIndicatorCommands(ActiveGsGlobal->Width, ActiveGsGlobal->Height);
            if (indicator != nullptr && indicator->get_Count() > 0) {
                gsKit_set_scissor(ActiveGsGlobal, GS_SCISSOR_RESET);
                for (int32_t commandIndex = 0; commandIndex < indicator->get_Count(); ++commandIndex) {
                    const ::RenderCommand2DType type = indicator->GetCommandType(commandIndex);
                    if (type == ::RenderCommand2DType::RoundedRect) {
                        FlushGlyphBatch();
                        const int32_t payload = indicator->GetRoundedRectPayloadIndex(commandIndex);
                        DrawSolidQuad(indicator->GetRoundedRectBounds(payload), indicator->GetRoundedRectFillColor(payload), nullptr);
                    } else if (type == ::RenderCommand2DType::GlyphQuad) {
                        const int32_t payload = indicator->GetGlyphQuadPayloadIndex(commandIndex);
                        AppendGlyphQuadToBatch(indicator->GetGlyphQuadTexture(payload), indicator->GetGlyphQuadBounds(payload),
                            indicator->GetGlyphQuadSourceRect(payload), indicator->GetGlyphQuadColor(payload));
                    }
                }
                FlushGlyphBatch();
            }

            if (TexturedQuadAlphaStateActive) {
                gsKit_set_primalpha(ActiveGsGlobal, GS_SETREG_ALPHA(0, 0, 0, 0, 0), 0);
                ActiveGsGlobal->PrimAlphaEnable = GS_SETTING_OFF;
                TexturedQuadAlphaStateActive = false;
            }

            if (EnableDraw2dExecutionDiagnostics && !Draw2dExecutionDiagnosticsCompleted) {
                Draw2dExecutionDiagnosticsCompleted = true;
            }
        }

        void DrawSprite(ISpriteDrawable2D* sprite) override {
            if (ActiveGsGlobal == 0 || sprite == nullptr || sprite->get_Texture() == nullptr || sprite->get_Parent() == nullptr) {
                return;
            }

            DrawTexturedQuad(sprite->get_Texture(), ::Batch2DGeometry::ResolveSpriteQuad(sprite),
                sprite->get_SourceRect(), sprite->get_Color(), nullptr);
        }

        void DrawText(ITextDrawable2D* text) override {
            if (ActiveGsGlobal == 0 || text == nullptr || text->get_Parent() == nullptr) {
                return;
            }

            ::FontAsset* font = text->get_Font();
            if (font == nullptr || font->get_FontInfo() == nullptr || font->get_Texture() == nullptr) {
                return;
            }

            HeCppString content = text->get_Text();
            const RealEvaluation fontScale = RealMath::Max(text->get_FontScale(), RealEvaluation(0.0001f));
            if (text->get_WrapText()) {
                const RealEvaluation wrappedWidth = static_cast<RealEvaluation>(text->get_Size().X) / fontScale;
                content = TextLayoutUtils::WrapText(content, font, std::max(static_cast<int32_t>(1), static_cast<int32_t>(RealMath::Round(wrappedWidth, MidpointRounding::AwayFromZero))));
            }

            const RealEvaluation lineHeight = RealMath::Max(RealEvaluation(font->get_LineHeight()) * fontScale, RealEvaluation(1));
            const RealEvaluation baseX = RealMath::Round(text->get_Parent()->get_Position().X, MidpointRounding::AwayFromZero);
            const RealEvaluation baseY = RealMath::Round(text->get_Parent()->get_Position().Y, MidpointRounding::AwayFromZero);
            RealEvaluation offsetX = 0.0;
            RealEvaluation offsetY = 0.0;

            for (int32_t index = 0; index < static_cast<int32_t>(content.size()); index++) {
                const char character = content[static_cast<std::size_t>(index)];
                if (character == '\n') {
                    offsetY += lineHeight;
                    offsetX = 0.0;
                    continue;
                }

                if (character == '\r') {
                    continue;
                }

                if (character == ' ') {
                    offsetX += static_cast<RealEvaluation>(font->get_FontInfo()->get_SpaceWidth()) * fontScale;
                    continue;
                }

                ::FontChar glyph;
                if (font->get_Characters() == nullptr || !font->get_Characters()->TryGetValue(character, glyph)) {
                    continue;
                }

                const RealEvaluation glyphWidth = static_cast<RealEvaluation>(glyph.SourceRect.Z) * static_cast<RealEvaluation>(font->get_AtlasWidth()) * fontScale;
                const RealEvaluation glyphHeight = static_cast<RealEvaluation>(glyph.SourceRect.W) * static_cast<RealEvaluation>(font->get_AtlasHeight()) * fontScale;
                const RealEvaluation drawY = baseY + RealMath::Round(offsetY, MidpointRounding::AwayFromZero) + (static_cast<RealEvaluation>(glyph.OffsetY) * fontScale);
                DrawTexturedQuad(
                    font->get_Texture(),
                    ::float4(static_cast<float>(baseX + offsetX), static_cast<float>(drawY), static_cast<float>(glyphWidth), static_cast<float>(glyphHeight)),
                    glyph.SourceRect,
                    text->get_Color(),
                    nullptr);

                const RealEvaluation advanceWidth = glyph.AdvanceWidth > 0.0f
                    ? static_cast<RealEvaluation>(glyph.AdvanceWidth) * fontScale
                    : glyphWidth;
                offsetX += advanceWidth;
            }
        }

        void DrawRoundedRect(IRoundedRectDrawable2D* shape) override {
            if (ActiveGsGlobal == 0 || shape == nullptr || shape->get_Parent() == nullptr) {
                return;
            }

            const ::float3 position = shape->get_Parent()->get_Position();
            const ::int2 size = shape->get_Size();
            DrawSolidQuad(::float4(position.X, position.Y, static_cast<float>(size.X), static_cast<float>(size.Y)), shape->get_FillColor(), nullptr);
        }

    private:
        ::RenderCommandListBuilder2D* CommandListBuilder;
        bool TexturedQuadAlphaStateActive;
        std::vector<GSPRIMUVPOINT> GlyphBatchVertices;
        ::RuntimeTexture* GlyphBatchTexture;
        /// Borrows the map entry only until flush or pre-release invalidation; no texture is owned here.
        Ps2TextureRecord* GlyphBatchTextureRecord;
        std::vector<GSPRIMUVPOINT> StaticGlyphVertices;
        ::RenderCommandList2D* StaticGlyphCommandList;
        int32_t StaticGlyphCommandListVersion;
        ::RuntimeTexture* StaticGlyphTexture;
        /// Makes renderer teardown idempotent while the native host retains its static renderer instance.
        bool IsDisposed;
        /// Avoids allocating or removing an event subscriber when bounded metadata reuse is disabled or cannot fit.
        bool IsSceneInvalidationSubscribed;

        /// Runs before SceneManager disposes entity roots, queue membership or the scene's borrowed font assets.
        void HandleSceneUnloading(::SceneManager*, ::SceneUnloadingEventArgs*) {
            InvalidateTextCommandReuse();
        }

        bool TryDrawStaticGlyphCommandList(::RenderCommandList2D* commandList) {
            if (commandList == nullptr || commandList->get_Count() <= 0) {
                return false;
            }

            if (commandList == StaticGlyphCommandList
                && commandList->get_Version() == StaticGlyphCommandListVersion
                && StaticGlyphTexture != nullptr
                && !StaticGlyphVertices.empty()) {
#if HE_PS2_MENU_BENCHMARK
                FrameTimingPlaybackProfile.Count(helengine::ps2::Ps2PlaybackCounter::BatchedGlyphQuads,
                    StaticGlyphVertices.size() / 2);
#endif
                DrawGlyphVertices(StaticGlyphTexture, StaticGlyphVertices);
                return true;
            }

            ::RuntimeTexture* glyphTexture = nullptr;
            for (int32_t commandIndex = 0; commandIndex < commandList->get_Count(); commandIndex++) {
                if (commandList->GetCommandType(commandIndex) != ::RenderCommand2DType::GlyphQuad) {
                    return false;
                }

                const int32_t payloadIndex = commandList->GetGlyphQuadPayloadIndex(commandIndex);
                ::RuntimeTexture* commandTexture = commandList->GetGlyphQuadTexture(payloadIndex);
                if (commandTexture == nullptr || (glyphTexture != nullptr && glyphTexture != commandTexture)) {
                    return false;
                }

                glyphTexture = commandTexture;
            }

            GlyphBatchVertices.clear();
            GlyphBatchTexture = glyphTexture;
            GlyphBatchTextureRecord = nullptr;
            for (int32_t commandIndex = 0; commandIndex < commandList->get_Count(); commandIndex++) {
                const int32_t payloadIndex = commandList->GetGlyphQuadPayloadIndex(commandIndex);
                AppendGlyphQuadToBatch(
                    commandList->GetGlyphQuadTexture(payloadIndex),
                    commandList->GetGlyphQuadBounds(payloadIndex),
                    commandList->GetGlyphQuadSourceRect(payloadIndex),
                    commandList->GetGlyphQuadColor(payloadIndex), nullptr, false);
            }

            if (GlyphBatchVertices.empty()) {
                return false;
            }

            StaticGlyphVertices = GlyphBatchVertices;
            StaticGlyphCommandList = commandList;
            StaticGlyphCommandListVersion = commandList->get_Version();
            StaticGlyphTexture = GlyphBatchTexture;
            DrawGlyphVertices(StaticGlyphTexture, StaticGlyphVertices);
            GlyphBatchVertices.clear();
            GlyphBatchTexture = nullptr;
            GlyphBatchTextureRecord = nullptr;
            return true;
        }

        /// Encodes a normal bounded batch, resolving/uploading its borrowed texture once.
        /// Static-cache construction bypasses only the capacity flush, preserving its existing full-cache behavior.
        void AppendGlyphQuadToBatch(
            ::RuntimeTexture* runtimeTexture,
            const ::float4& bounds,
            const ::float4& sourceRect,
            const ::byte4& color,
            const ::float4* clipRect = nullptr,
            bool bounded = true) {
            if (ActiveGsGlobal == nullptr || runtimeTexture == nullptr) {
                return;
            }

            if (GlyphBatchTexture != nullptr && GlyphBatchTexture != runtimeTexture) {
                FlushGlyphBatch();
            }

            if (bounded && helengine::ps2::Ps2GlyphBatch::IsFull(GlyphBatchVertices.size())) {
                FlushGlyphBatch();
            }

            if (GlyphBatchTextureRecord == nullptr) {
                auto textureIt = TextureRecords.find(runtimeTexture);
                if (textureIt == TextureRecords.end()) {
                    if (clipRect != nullptr && (!Pending2dCommandTraceSceneId.empty() || LoggedFirst2dCommandTrace)) {
                        BootLog(std::string("draw2d textured missing texture record texture=") + runtimeTexture->get_Id()
                            + " sceneId=" + (Pending2dCommandTraceSceneId.empty() ? std::string("unknown") : Pending2dCommandTraceSceneId));
                    }
                    return;
                }
                if (!EnsureTextureUploaded(textureIt->second)) {
                    if (clipRect != nullptr) {
                        BootLog(std::string("draw2d textured upload failed texture=") + runtimeTexture->get_Id()
                            + " width=" + std::to_string(textureIt->second.Texture.Width)
                            + " height=" + std::to_string(textureIt->second.Texture.Height));
                    }
                    return;
                }
                GlyphBatchTexture = runtimeTexture;
                GlyphBatchTextureRecord = &textureIt->second;
            }

            ::float4 clippedBounds = bounds;
            ::float4 clippedSource = sourceRect;
            if (clipRect != nullptr && !TryClipQuadToRect(*clipRect, clippedBounds, clippedSource)) return;
            helengine::ps2::Ps2GlyphBatch::Append(GlyphBatchVertices, ActiveGsGlobal, GlyphBatchTextureRecord->Texture,
                static_cast<float>(clippedBounds.X), static_cast<float>(clippedBounds.Y), static_cast<float>(clippedBounds.Z), static_cast<float>(clippedBounds.W),
                static_cast<float>(clippedSource.X), static_cast<float>(clippedSource.Y), static_cast<float>(clippedSource.Z), static_cast<float>(clippedSource.W),
                color.X, color.Y, color.Z, color.W, clipRect != nullptr);
#if HE_PS2_MENU_BENCHMARK
            FrameTimingPlaybackProfile.Count(helengine::ps2::Ps2PlaybackCounter::BatchedGlyphQuads);
#endif
        }

        /// Submits a nonempty batch in order and clears borrowed state even when clipping produced no vertices.
        void FlushGlyphBatch() {
            if (GlyphBatchVertices.empty()) {
                GlyphBatchTexture = nullptr;
                GlyphBatchTextureRecord = nullptr;
                return;
            }

#if HE_PS2_MENU_BENCHMARK
            FrameTimingPlaybackProfile.Count(helengine::ps2::Ps2PlaybackCounter::NonemptyGlyphFlushes);
#endif
            DrawGlyphVertices(GlyphBatchTexture, GlyphBatchVertices, GlyphBatchTextureRecord);
            GlyphBatchVertices.clear();
            GlyphBatchTexture = nullptr;
            GlyphBatchTextureRecord = nullptr;
        }

        /// Uses the active batch's resolved record, or resolves the existing static cache once per submission.
        void DrawGlyphVertices(::RuntimeTexture* runtimeTexture, const std::vector<GSPRIMUVPOINT>& vertices,
            Ps2TextureRecord* record = nullptr) {
            if (record == nullptr) {
                auto textureIt = TextureRecords.find(runtimeTexture);
                if (textureIt == TextureRecords.end()) throw std::invalid_argument("PS2 glyph batch texture record is required.");
                record = &textureIt->second;
            }

            if (!TexturedQuadAlphaStateActive) {
                gsKit_set_test(ActiveGsGlobal, GS_ATEST_OFF);
                gsKit_set_primalpha(ActiveGsGlobal, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
                ActiveGsGlobal->PrimAlphaEnable = GS_SETTING_ON;
                TexturedQuadAlphaStateActive = true;
            }

            helengine::ps2::QueueNativeTextureAlpha(ActiveGsGlobal, &record->Texture);
            gskit_prim_list_sprite_texture_uv_3d(
                ActiveGsGlobal,
                &record->Texture,
                static_cast<int>(vertices.size()),
                vertices.data());
#if HE_PS2_MENU_BENCHMARK
            FrameTimingPlaybackProfile.Count(helengine::ps2::Ps2PlaybackCounter::SubmittedPrimitives, vertices.size() / 2);
#endif
        }

        void DrawSolidQuad(::float4 bounds, const ::byte4& color, const ::float4* clipRect) {
            if (ActiveGsGlobal == 0) {
                return;
            }

            if (EnableDraw2dExecutionDiagnostics && !Draw2dExecutionDiagnosticsCompleted) {
                BootLog(
                    std::string("draw2d solid begin index=")
                    + std::to_string(ActiveDraw2dDiagnosticCommandIndex)
                    + " bounds="
                    + FormatFloat4(bounds));
            }

            if (clipRect != nullptr) {
                ::float4 sourceRect(0.0f, 0.0f, 1.0f, 1.0f);
                if (!TryClipQuadToRect(*clipRect, bounds, sourceRect)) {
                    return;
                }
            }

            const u64 rgba = ResolveSpriteRgba(color);
#if HE_PS2_MENU_BENCHMARK
            FrameTimingPlaybackProfile.Count(helengine::ps2::Ps2PlaybackCounter::SubmittedPrimitives);
#endif
            if (!TexturedQuadAlphaStateActive) {
                gsKit_set_test(ActiveGsGlobal, GS_ATEST_OFF);
                gsKit_set_primalpha(ActiveGsGlobal, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
                ActiveGsGlobal->PrimAlphaEnable = GS_SETTING_ON;
                TexturedQuadAlphaStateActive = true;
            }
            gsKit_prim_sprite(
                ActiveGsGlobal,
                static_cast<float>(bounds.X),
                static_cast<float>(bounds.Y),
                static_cast<float>(bounds.X + bounds.Z),
                static_cast<float>(bounds.Y + bounds.W),
                0,
                rgba);

            if (EnableDraw2dExecutionDiagnostics && !Draw2dExecutionDiagnosticsCompleted) {
                BootLog(
                    std::string("draw2d solid end index=")
                    + std::to_string(ActiveDraw2dDiagnosticCommandIndex)
                    + " bounds="
                    + FormatFloat4(bounds));
            }
        }

        /// Keeps unrotated glyph geometry on the existing sprite primitive path.
        void DrawTexturedQuad(::RuntimeTexture* runtimeTexture, ::float4 bounds, ::float4 sourceRect, const ::byte4& color, const ::float4* clipRect) {
            ::SpriteQuad2D quad;
            quad.TopLeft = ::float2(bounds.X, bounds.Y);
            quad.TopRight = ::float2(bounds.X + bounds.Z, bounds.Y);
            quad.BottomRight = ::float2(bounds.X + bounds.Z, bounds.Y + bounds.W);
            quad.BottomLeft = ::float2(bounds.X, bounds.Y + bounds.W);
            DrawTexturedQuad(runtimeTexture, quad, sourceRect, color, clipRect);
        }

        /// Submits exact resolved sprite corners and clips their interpolated UVs.
        void DrawTexturedQuad(::RuntimeTexture* runtimeTexture, const ::SpriteQuad2D& quad, ::float4 sourceRect, const ::byte4& color, const ::float4* clipRect) {
            ::float4 bounds(quad.TopLeft.X, quad.TopLeft.Y, quad.TopRight.X - quad.TopLeft.X, quad.BottomLeft.Y - quad.TopLeft.Y);
            if (ActiveGsGlobal == 0 || runtimeTexture == nullptr) {
                return;
            }

            if (EnableDraw2dExecutionDiagnostics && !Draw2dExecutionDiagnosticsCompleted) {
                BootLog(
                    std::string("draw2d textured begin index=")
                    + std::to_string(ActiveDraw2dDiagnosticCommandIndex)
                    + " texture="
                    + runtimeTexture->get_Id()
                    + " bounds="
                    + FormatFloat4(bounds));
            }

            auto textureIt = TextureRecords.find(runtimeTexture);
            if (textureIt == TextureRecords.end()) {
                if (!Pending2dCommandTraceSceneId.empty() || LoggedFirst2dCommandTrace) {
                    BootLog(
                        std::string("draw2d textured missing texture record texture=")
                        + runtimeTexture->get_Id()
                        + " sceneId="
                        + (Pending2dCommandTraceSceneId.empty() ? std::string("unknown") : Pending2dCommandTraceSceneId));
                }
                return;
            }

            Ps2TextureRecord& record = textureIt->second;
            if (!EnsureTextureUploaded(record)) {
                BootLog(
                    std::string("draw2d textured upload failed texture=")
                    + runtimeTexture->get_Id()
                    + " width="
                    + std::to_string(record.Texture.Width)
                    + " height="
                    + std::to_string(record.Texture.Height));
                return;
            }

            const double textureWidth = static_cast<double>(record.Texture.Width);
            const double textureHeight = static_cast<double>(record.Texture.Height);
            const auto polygon = helengine::ps2::Ps2TexturedQuadGeometry::CreateCorners(
                static_cast<double>(quad.TopLeft.X), static_cast<double>(quad.TopLeft.Y), static_cast<double>(quad.TopRight.X), static_cast<double>(quad.TopRight.Y),
                static_cast<double>(quad.BottomRight.X), static_cast<double>(quad.BottomRight.Y), static_cast<double>(quad.BottomLeft.X), static_cast<double>(quad.BottomLeft.Y),
                static_cast<double>(sourceRect.X), static_cast<double>(sourceRect.Y), static_cast<double>(sourceRect.Z), static_cast<double>(sourceRect.W));
            const auto primitive = helengine::ps2::Ps2TexturedQuadPrimitive::FromCorners(polygon, textureWidth, textureHeight,
                clipRect != nullptr, clipRect != nullptr ? static_cast<double>(clipRect->X) : 0, clipRect != nullptr ? static_cast<double>(clipRect->Y) : 0,
                clipRect != nullptr ? static_cast<double>(clipRect->Z) : 0, clipRect != nullptr ? static_cast<double>(clipRect->W) : 0);
            if (primitive.IsRotated) {
                if (primitive.TriangleCount() == 0) {
                    return;
                }
            } else if (clipRect != nullptr && !TryClipQuadToRect(*clipRect, bounds, sourceRect)) {
                return;
            }

            const double sourceX = static_cast<double>(sourceRect.X) * textureWidth;
            const double sourceY = static_cast<double>(sourceRect.Y) * textureHeight;
            const double sourceWidth = static_cast<double>(sourceRect.Z) * textureWidth;
            const double sourceHeight = static_cast<double>(sourceRect.W) * textureHeight;
            const u64 rgba = ResolveTexturedSpriteRgba(color);
            if (!TexturedQuadAlphaStateActive) {
                gsKit_set_test(ActiveGsGlobal, GS_ATEST_OFF);
                gsKit_set_primalpha(ActiveGsGlobal, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
                ActiveGsGlobal->PrimAlphaEnable = GS_SETTING_ON;
                TexturedQuadAlphaStateActive = true;
            }
            if (EnableDraw2dExecutionDiagnostics && !Draw2dExecutionDiagnosticsCompleted) {
                BootLog(
                    std::string("draw2d textured submit index=")
                    + std::to_string(ActiveDraw2dDiagnosticCommandIndex)
                    + " texture="
                    + runtimeTexture->get_Id());
            }
            helengine::ps2::QueueNativeTextureAlpha(ActiveGsGlobal, &record.Texture);
            if (TexturedSpriteColorAuditCount < 2) {
                ++TexturedSpriteColorAuditCount;
                BootLog("render2d textured color audit sample=" + std::to_string(TexturedSpriteColorAuditCount)
                    + " texture=" + runtimeTexture->get_Id() + " sourceColor=" + FormatByte4(color)
                    + " gsRgbaq=" + std::to_string(rgba)
                    + " gsRed=" + std::to_string(rgba & 255u)
                    + " gsGreen=" + std::to_string((rgba >> 8) & 255u)
                    + " gsBlue=" + std::to_string((rgba >> 16) & 255u)
                    + " gsAlpha=" + std::to_string((rgba >> 24) & 255u)
                    + " tcc=" + std::to_string(ActiveGsGlobal->PrimAlphaEnable)
                    + " sdkTfx=0 texA=" + std::to_string(helengine::ps2::GetNativeTextureAlpha(&record.Texture))
                    + " psm=" + std::to_string(record.Texture.PSM)
                    + " width=" + std::to_string(record.Texture.Width) + " height=" + std::to_string(record.Texture.Height));
            }
#if HE_PS2_MENU_BENCHMARK
            FrameTimingPlaybackProfile.Count(helengine::ps2::Ps2PlaybackCounter::SubmittedPrimitives,
                primitive.IsRotated ? primitive.TriangleCount() : 1);
#endif
            if (primitive.IsRotated) {
                const helengine::ps2::Ps2TexturedVertex& first = primitive.Polygon.Vertices[0];
                for (std::size_t index = 1; index + 1 < primitive.Polygon.Count; ++index) {
                    const helengine::ps2::Ps2TexturedVertex& second = primitive.Polygon.Vertices[index];
                    const helengine::ps2::Ps2TexturedVertex& third = primitive.Polygon.Vertices[index + 1];
                    gsKit_prim_triangle_texture(ActiveGsGlobal, &record.Texture,
                        static_cast<float>(first.X), static_cast<float>(first.Y), static_cast<float>(first.U), static_cast<float>(first.V),
                        static_cast<float>(second.X), static_cast<float>(second.Y), static_cast<float>(second.U), static_cast<float>(second.V),
                        static_cast<float>(third.X), static_cast<float>(third.Y), static_cast<float>(third.U), static_cast<float>(third.V),
                        0.0f, rgba);
                }
            } else {
                gsKit_prim_sprite_texture(
                ActiveGsGlobal,
                &record.Texture,
                static_cast<float>(bounds.X),
                static_cast<float>(bounds.Y),
                static_cast<float>(sourceX),
                static_cast<float>(sourceY),
                static_cast<float>(bounds.X + bounds.Z),
                static_cast<float>(bounds.Y + bounds.W),
                static_cast<float>(sourceX + sourceWidth),
                static_cast<float>(sourceY + sourceHeight),
                0.0f,
                rgba);
            }
            if (EnableDraw2dExecutionDiagnostics && !Draw2dExecutionDiagnosticsCompleted) {
                BootLog(
                    std::string("draw2d textured end index=")
                    + std::to_string(ActiveDraw2dDiagnosticCommandIndex)
                    + " texture="
                    + runtimeTexture->get_Id()
                    + " bounds="
                    + FormatFloat4(bounds));
            }
        }
    };

    Ps2RenderManager2D RenderManager2DBackend;
    helengine::ps2::Ps2RenderManager3D RenderManager3DBackend;
}

void HelenginePs2DebugLog(const std::string& message) {
    BootLog(message);
}

namespace helengine::ps2 {
    Ps2BootHost::Ps2BootHost()
        : EngineCore(0),
          EngineOptions(0),
          EngineRuntimeDiagnosticsProvider(0),
          EnginePlatformInfo(0),
          EngineAudioBackend(0),
          EngineInputBackend(0),
          EngineRenderManager2D(0),
          EngineRenderManager3D(0),
          GsGlobal(0),
          ActiveVideoSettings{},
          StartupSceneLoaded(false) {
    }

    int Ps2BootHost::Run() {
        try {
            if (!InitializeRuntime()) {
                FatalHalt("runtime init returned false");
            }

            if (!LoadVideoModeBootRecord()) {
                FatalHalt("video mode boot record load returned false");
            }

            if (!InitializeGraphics()) {
                FatalHalt("graphics init returned false");
            }

            BootLog(std::string("startup scene load begin ") + Ps2BootVersionStamp);
            StartupSceneLoaded = LoadPackagedStartupScene();
            BootLog(StartupSceneLoaded ? "startup scene load succeeded" : "startup scene load failed");

            if (!StartupSceneLoaded) {
                BootLog("startup scene load failed; halting");
                PresentBootLogHistoryToDebugConsole();
                if (GsGlobal != 0) {
                    gsKit_sync_flip(GsGlobal);
                }
                while (true) {
                }
            }

                        if (EnableStartupScenePreRenderHalt) {
                            BootLog("startup scene pre-render halt");
                            PresentBootLogHistoryToDebugConsole();
                            if (GsGlobal != 0) {
                                gsKit_sync_flip(GsGlobal);
                            }
                while (true) {
                }
            }

            PresentBootFrame();
            return 0;
        } catch (Exception* exception) {
            FatalHalt(std::string("run exception: ") + (exception != nullptr ? exception->what() : "null"));
        } catch (const std::exception& exception) {
            FatalHalt(std::string("run std exception: ") + exception.what());
        } catch (...) {
            FatalHalt("run unknown exception");
        }
    }

    bool Ps2BootHost::InitializeRuntime() {
        BootLog(std::string("boot version: ") + Ps2BootVersionStamp);
        BootLog("runtime init");
        BootLog("cdvd init begin");
        sceCdInit(SCECdINoD);
        sceCdDiskReady(0);
        BootLog("cdvd ready");
        EngineOptions = new CoreInitializationOptions();
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
        if(!BenchmarkClock().Arm())helengine::ps2::ActivePs2Benchmark().ClockFault();
#if HE_PS2_BENCHMARK_TRACE
        EngineOptions->set_CpuProfileSink(&BenchmarkSink());
#endif
#endif
        EngineOptions->set_ContentStreamSource(new helengine::ps2::Ps2DiscContentStreamSource());
        EngineOptions->set_UpdateOrderLayers(1);
        EngineOptions->set_RenderOrderLayers3D(1);
        EngineOptions->set_UpdateListInitialCapacity(4);
        EngineOptions->set_RenderList2DInitialCapacity(4);
        EngineOptions->set_RenderList3DInitialCapacity(4);
        EngineOptions->set_PhysicsFixedStepSeconds(1.0 / 20.0);
        EngineOptions->set_PhysicsMaxStepsPerUpdate(1);
        EngineOptions->set_SceneLoadingBudgetMilliseconds(Ps2SceneStartup::ValidateBudget(
            he_get_runtime_scene_loading_budget_milliseconds()));
        EngineOptions->set_SceneCatalog(BuildRuntimeSceneCatalogFromManifest());
        EngineOptions->set_StandardPlatformInputConfiguration(BuildStandardPlatformInputConfigurationFromManifest());
        EngineCore = new Core(EngineOptions);
        EngineOptions = EngineCore->get_InitializationOptions();
        EngineRuntimeDiagnosticsProvider = new Ps2BootRuntimeDiagnosticsProvider();
        EngineOptions->set_RuntimeDiagnosticsProvider(EngineRuntimeDiagnosticsProvider);
#if HE_PS2_HAS_SCENE_LOAD_TIMING_DIAGNOSTICS_INTERFACE
        BootLog(
            he_cpp_try_cast<IRuntimeSceneLoadTimingDiagnosticsProvider>(EngineRuntimeDiagnosticsProvider) != nullptr
                ? "scene load timing diagnostics provider attached"
                : "scene load timing diagnostics provider missing");
#else
        BootLog("scene load timing diagnostics provider unavailable");
#endif

        BootLog("input bridge init");
        EngineInputBackend = new Ps2InputBackend();
        if (!EngineInputBackend->Initialize()) {
            BootLog("pad bridge init failed");
            return false;
        }
        BootLog("input bridge ready");

        BootLog("audio bridge init");
        EngineAudioBackend = new Ps2AudioBackend();
        BootLog("audio bridge ready");

        EngineRenderManager2D = &RenderManager2DBackend;
        EngineRenderManager3D = &RenderManager3DBackend;
        EnginePlatformInfo = new PlatformInfo(HE_RUNTIME_PS2_PLATFORM_NAME, HE_RUNTIME_PS2_PLATFORM_VERSION);
        BootLog("core initialize begin");
        EngineCore->Initialize(
            EngineRenderManager3D,
            EngineRenderManager2D,
            EngineInputBackend,
            EnginePlatformInfo,
            EngineOptions);
#if HE_PS2_HAS_GENERATED_RUNTIME_MODULES
        ::RegisterGeneratedRuntimeModules(EngineCore);
#endif
        EngineCore->SetAudioBackend(EngineAudioBackend);
        BootLog("core initialized");
        RenderManager2DBackend.ConfigureTextCommandReuse(
            he_get_runtime_render2d_text_command_reuse_memory_budget_bytes(), EngineCore->get_SceneManager());
#if HE_PS2_HAS_PHYSICS3D_RUNTIME_REGISTRATION && !HE_PS2_HAS_GENERATED_RUNTIME_MODULES
        if (EnablePackagedPhysics3DRegistration && HasPackagedPhysics3DScenes()) {
            if (EnablePhysicsWarmupTrace) {
                HostLogLabeledMemoryDiagnostics("before-physics-register", EngineCore);
            }
            BootLog("physics runtime register begin");
            Physics3DRuntimeComponentRegistration::Register(EngineCore);
            BootLog("physics runtime registered");
            if (EnablePhysicsWarmupTrace) {
                HostLogLabeledMemoryDiagnostics("after-physics-register", EngineCore);
            }
        }
#endif
        return true;
    }

    bool Ps2BootHost::LoadVideoModeBootRecord() {
        const char* path = Ps2VideoModeBootRecordReader::RuntimePath;
        std::FILE* file = std::fopen(path, "rb");
        if (file == nullptr) {
            const int openError = errno;
            sceCdlFILE recordInfo{};
            const int searchResult = sceCdSearchFile(&recordInfo, "\\VIDMODE.BIN;1");
            BootLog(std::string("video mode record search=") + std::to_string(searchResult)
                + " bytes=" + std::to_string(recordInfo.size));
            BootLogDiscProbe("video-mode-record", path);
            FatalHalt(std::string("video mode boot record open failed: ") + path
                + " errno=" + std::to_string(openError) + " (" + std::strerror(openError) + ")");
        }

        std::uint8_t bytes[Ps2VideoModeBootRecordReader::RecordSize + 1];
        std::size_t length = std::fread(bytes, 1, sizeof(bytes), file);
        std::fclose(file);
        Ps2VideoModeBootRecord record{};
        const char* error = nullptr;
        if (!Ps2VideoModeBootRecordReader::TryParse(bytes, length, record, error)) {
            FatalHalt(std::string("video mode boot record invalid: ") + error);
        }

        ActiveVideoSettings = Ps2VideoModeBootRecordReader::ResolveGsSettings(record);
        BootLog(std::string("video mode: ") + (ActiveVideoSettings.IsPal ? "PAL " : "NTSC ")
            + std::to_string(ActiveVideoSettings.Width) + "x" + std::to_string(ActiveVideoSettings.Height)
            + (ActiveVideoSettings.IsInterlaced ? "i" : "p"));
        return true;
    }

    bool Ps2BootHost::InitializeGraphics() {
        BootLog("graphics init");
        BootLog("gsKit init global begin");
        GsGlobal = gsKit_init_global();
        ActiveGsGlobal = GsGlobal;

        if (GsGlobal == 0) {
            BootLog("gsKit_init_global failed");
            return false;
        }

        RenderManager3DBackend.SetGsGlobal(GsGlobal);

        static_assert(Ps2VideoModeBootRecordReader::GsModeNtsc == GS_MODE_NTSC && Ps2VideoModeBootRecordReader::GsModePal == GS_MODE_PAL
                && Ps2VideoModeBootRecordReader::GsNonInterlaced == GS_NONINTERLACED && Ps2VideoModeBootRecordReader::GsInterlaced == GS_INTERLACED
                && Ps2VideoModeBootRecordReader::GsField == GS_FIELD && Ps2VideoModeBootRecordReader::GsFrame == GS_FRAME,
            "Ps2VideoModeBootRecordReader's GS constants must equal gsKit's");
        const Ps2GsScreenFields screen = Ps2VideoModeBootRecordReader::ResolveGsScreenFields(ActiveVideoSettings);
        GsGlobal->Mode = screen.Mode;
        GsGlobal->Interlace = screen.Interlace;
        GsGlobal->Field = screen.Field;
        GsGlobal->Aspect = GS_ASPECT_4_3;
        GsGlobal->Width = screen.Width;
        GsGlobal->Height = screen.Height;
        GsGlobal->PSM = GS_PSM_CT16;
        GsGlobal->PSMZ = GS_PSMZ_16;
        GsGlobal->DoubleBuffering = GS_SETTING_ON;
        GsGlobal->ZBuffering = GS_SETTING_ON;
        RenderManager3DBackend.SetHdrEnabled(false);

        dmaKit_init(
            D_CTRL_RELE_OFF,
            D_CTRL_MFD_OFF,
            D_CTRL_STS_UNSPEC,
            D_CTRL_STD_OFF,
            D_CTRL_RCYC_8,
            1 << DMA_CHANNEL_GIF);
        dmaKit_chan_init(DMA_CHANNEL_GIF);
        dma_channel_initialize(DMA_CHANNEL_VIF1, NULL, 0);
        dma_channel_fast_waits(DMA_CHANNEL_VIF1);
        UploadVuOpaqueMicroProgram();
        InitializeVuOpaqueDoubleBuffer();

        gsKit_init_screen(GsGlobal);
        std::string screenError;
        if (!Ps2VideoModeBootRecordReader::VerifyGsInit(ActiveVideoSettings, GsGlobal->MagH, GsGlobal->MagV, GsGlobal->DW, GsGlobal->DH,
                GsGlobal->Field, GsGlobal->Interlace, screenError)) {
            FatalHalt(screenError);
        }
        // Repeat-mode texture addressing so tiled UVs wrap instead of smearing the edge texels.
        gsKit_set_clamp(GsGlobal, GS_CMODE_REPEAT);
        EngineRenderManager3D->AddWindow(
            0,
            static_cast<int32_t>(GsGlobal->Width),
            static_cast<int32_t>(GsGlobal->Height));
        EngineRenderManager3D->SetWindowPixelAspect(0, screen.WindowPixelAspect);
        BootLog(std::string("vram frame0=") + std::to_string(GsGlobal->ScreenBuffer[0])
            + " frame1=" + std::to_string(GsGlobal->ScreenBuffer[1])
            + " z=" + std::to_string(GsGlobal->ZBuffer)
            + " textures=" + std::to_string(GsGlobal->TexturePointer)
            + " page-grid-bytes=" + std::to_string(Ps2VideoModeBootRecordReader::ResolvePageGridBufferBytes(GsGlobal->Width, GsGlobal->Height)));
        gsKit_mode_switch(GsGlobal, GS_ONESHOT);
        BootLog("graphics ready");
        return true;
    }

    bool Ps2BootHost::LoadPackagedStartupScene() {
        try {
            const char* startupScenePhysicalPath = he_get_runtime_ps2_startup_scene_path();
            if (startupScenePhysicalPath == nullptr || startupScenePhysicalPath[0] == '\0') {
                BootLog("no startup scene configured");
                return false;
            }

            BootLog(std::string("startup scene path: ") + startupScenePhysicalPath);
            BootLogDiscProbe("startup-scene-cdrom", startupScenePhysicalPath);
            std::string startupSceneDiscTokenPath = startupScenePhysicalPath;
            if (startupSceneDiscTokenPath.rfind("cdrom0:", 0) == 0 && startupSceneDiscTokenPath.length() > 7) {
                startupSceneDiscTokenPath = startupSceneDiscTokenPath.substr(7);
                BootLogDiscProbe("startup-scene-token", startupSceneDiscTokenPath.c_str());
            }
            BootLogDiscProbe("startup-probe-elf", "cdrom0:\\HELENGIN.ELF;1");
            BootLogDiscProbe("startup-probe-cnf", "cdrom0:\\SYSTEM.CNF;1");
            std::string menuSceneProbePath = ResolvePs2CookedAssetOpenPath("cooked/scenes/demodiscmainmenu.hasset");
            if (!menuSceneProbePath.empty()) {
                BootLogDiscProbe("startup-probe-menu-scene", menuSceneProbePath.c_str());
            }
            std::string cubesSceneProbePath = ResolvePs2CookedAssetOpenPath("cooked/scenes/rendering/textured_cube_grid.hasset");
            if (!cubesSceneProbePath.empty()) {
                BootLogDiscProbe("startup-probe-cubes-scene", cubesSceneProbePath.c_str());
            }
            std::string startupSceneId = ResolveStartupSceneIdFromManifest();
            if (StartupSceneDiagnosticOverrideId != nullptr && StartupSceneDiagnosticOverrideId[0] != '\0') {
                startupSceneId = StartupSceneDiagnosticOverrideId;
                BootLog(std::string("startup scene override id: ") + startupSceneId);
            }
            BootLog(std::string("startup scene id: ") + startupSceneId);
            if (EngineCore != nullptr && EngineCore->get_SceneManager() != nullptr) {
                const char* loadingSceneId = he_get_runtime_loading_screen_scene_id();
                if (loadingSceneId == nullptr) {
                    throw std::invalid_argument("PS2 loading scene metadata is missing.");
                }
                if (loadingSceneId[0] != '\0') {
                    std::size_t count = 0;
                    const HERuntimeSceneCatalogEntry* entries = he_runtime_scene_catalog_entries(&count);
                    bool found = false;
                    for (std::size_t index = 0; entries != nullptr && index < count; index++) {
                        if (entries[index].SceneId != nullptr && std::strcmp(entries[index].SceneId, loadingSceneId) == 0) {
                            found = true;
                            break;
                        }
                    }
                    if (!found) {
                        throw std::invalid_argument("PS2 configured loading scene is not in the packaged catalog.");
                    }
                }
                BootLog("startup preparing configured loading scene and requesting target transition");
                const std::clock_t startupSceneLoadStartTicks = std::clock();
                Ps2SceneStartup::Start(*EngineCore->get_SceneManager(), startupSceneId.c_str(), loadingSceneId);
                const std::clock_t startupSceneLoadEndTicks = std::clock();
                BootLog("startup scene bootstrap returned; target readiness advances at normal draw boundaries");
                if (EnableStartupSceneLoadTimingDiagnostic) {
                    if (EnableStartupScenePreRenderHalt) {
                        BootLogHistory.clear();
                    }

                    BootLog(
                        std::string("load ")
                        + startupSceneId
                        + "="
                        + FormatMillisecondsFromClockTicks(startupSceneLoadStartTicks, startupSceneLoadEndTicks));
                    Ps2BootRuntimeDiagnosticsProvider* diagnosticsProvider = he_cpp_try_cast<Ps2BootRuntimeDiagnosticsProvider*>(EngineRuntimeDiagnosticsProvider);
                    BootLogTimingSummary(diagnosticsProvider, "scene", "SceneManager.SceneContentLoad");
                    BootLogTimingSummary(diagnosticsProvider, "run", "RuntimeSceneLoadService.Load");
                    BootLogTimingSummary(diagnosticsProvider, "comp", "RuntimeSceneLoadService.ComponentDeserialize");
                    BootLogTimingSummary(diagnosticsProvider, "fcnt", "RuntimeSceneLoadService.AssetResolveFontContentLoad");
                    BootLogTimingSummary(diagnosticsProvider, "fatl", "RuntimeSceneLoadService.AssetResolveFontAtlasAttach");
                    BootLogTimingSummary(diagnosticsProvider, "txb", "RuntimeSceneLoadService.AssetResolveTextureBuild");
                    BootLogTimingValue("txo", CookedTextureOpenMilliseconds);
                    BootLogTimingValue("txr", CookedTextureBufferedReadMilliseconds);
                    BootLogTimingValue("txd", CookedTextureDeserializeMilliseconds);
                    BootLogTimingValue("txp", CookedTexturePopulateMilliseconds);
                    BootLogTimingValue("txc", CookedTextureRuntimeTextureCreateMilliseconds);
                }
                BootLog(std::string("startup scene scheduled: ") + startupScenePhysicalPath);
                return true;
            }

            BootLog("startup scene manager missing");
            return false;
        } catch (Exception* exception) {
            BootLogRuntimeException("startup scene", exception, EngineCore, true);
            delete exception;
            return false;
        } catch (const std::exception& exception) {
            BootLogRuntimeException("startup scene", exception, EngineCore, true);
            return false;
        } catch (...) {
            BootLogUnknownRuntimeException("startup scene", EngineCore, true);
            return false;
        }
    }

    void Ps2BootHost::PresentBootFrame() {
        if (GsGlobal == 0) {
            return;
        }

        bool loggedFirstUpdateComplete = false;
        bool loggedFirstDrawComplete = false;
        std::uint32_t frameHeartbeatIndex = 0u;
        while (true) {
            try {
                const std::uint32_t frameHeartbeat = frameHeartbeatIndex++;
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                auto& benchmark=helengine::ps2::ActivePs2Benchmark();
                if(benchmark.NeedsGuardConfirmation()){
                    benchmark.ConfirmSubmission(BenchmarkSceneReady(EngineCore),BenchmarkAppFrameId,
                        reinterpret_cast<std::uintptr_t>(EngineCore),static_cast<std::uint32_t>(GsGlobal->ActiveBuffer),BenchmarkReadUs());
                }
                if(benchmark.IsDone()&&!benchmark.WasExported())benchmark.Emit(EmitBenchmarkLine,nullptr);
                if(BenchmarkAppFrameId==UINT64_MAX)benchmark.AbortFrame();else ++BenchmarkAppFrameId;
                helengine::ps2::Ps2BenchmarkEndpoints benchmarkPhases{};
                helengine::ps2::Ps2BenchmarkSubmission benchmarkSubmission{};
                benchmarkSubmission.FrameId=BenchmarkAppFrameId;
                benchmarkSubmission.Core=reinterpret_cast<std::uintptr_t>(EngineCore);
                const bool benchmarkReady=BenchmarkSceneReady(EngineCore);
                const auto benchmarkFrameStart=BenchmarkReadUs();
                benchmark.Begin(BenchmarkAppFrameId,benchmarkReady,benchmarkFrameStart,
                    reinterpret_cast<std::uintptr_t>(EngineCore),static_cast<std::uint32_t>(GsGlobal->ActiveBuffer));
#endif
                if (EnableFrameBoundaryHeartbeatDiagnostics) {
                    BootLog(std::string("frame heartbeat=") + std::to_string(frameHeartbeat) + " stage=Begin");
                }
                const std::clock_t frameUpdateStartTicks = std::clock();
                std::clock_t frameUpdateEndTicks = frameUpdateStartTicks;
                std::clock_t frameDraw3dEndTicks = frameUpdateStartTicks;
                std::clock_t frameVifWaitEndTicks = frameUpdateStartTicks;
                std::clock_t frameGifWaitEndTicks = frameUpdateStartTicks;
                std::clock_t frameDrawEndTicks = frameUpdateStartTicks;
                std::clock_t framePresentEndTicks = frameUpdateStartTicks;
                const long frameHeapStartBytes = EnableFrameHeapPhaseDiagnostics ? static_cast<long>(mallinfo().uordblks) : 0;
                if (EnableFrameHeapPhaseDiagnostics && FrameHeapPhasePreviousFrameEndHeapBytes >= 0) {
                    FrameHeapPhaseBetweenFramesBytes += frameHeapStartBytes - FrameHeapPhasePreviousFrameEndHeapBytes;
                }
                long frameHeapAfterUpdateBytes = frameHeapStartBytes;
                long frameHeapAfterDraw3dBytes = frameHeapStartBytes;
                long frameHeapAfterDraw2dBytes = frameHeapStartBytes;
                if (EngineCore != 0) {
                    try {
                        if (ActiveUpdatePhaseDiagnosticMode == UpdatePhaseDiagnosticMode::Full) {
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                            benchmarkPhases.UpdateStart=BenchmarkReadUs();
#endif
                            EngineCore->Update();
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                            benchmarkPhases.UpdateEnd=BenchmarkReadUs();
                            benchmarkPhases.PreDrawStart=benchmarkPhases.UpdateEnd;
#endif
                            if (EnablePhysicsWarmupTrace && EnablePackagedPhysics3DRegistration && EngineCore->get_PhysicsRuntime() != nullptr) {
                                PhysicsWarmupUpdateCount += 1;
                                if (ShouldLogPhysicsWarmupUpdateCount(PhysicsWarmupUpdateCount)) {
                                    HostLogLabeledMemoryDiagnostics((std::string("after-update-") + std::to_string(PhysicsWarmupUpdateCount)).c_str(), EngineCore);
                                }
                            }
                            if (!loggedFirstUpdateComplete) {
                                if (EnableFirstUpdateStateHalt) {
                                    BootLogHistory.clear();
                                    ::ObjectManager* objectManager = EngineCore->get_ObjectManager();
                                    ::SceneManager* sceneManager = EngineCore->get_SceneManager();
                                    BootLog(
                                        "U1 ls="
                                        + std::to_string(sceneManager != nullptr && sceneManager->get_LoadedScenes() != nullptr ? sceneManager->get_LoadedScenes()->get_Count() : 0)
                                        + " ids="
                                        + BuildLoadedSceneIdsDiagnostic(sceneManager)
                                        + " ent="
                                        + std::to_string(objectManager != nullptr && objectManager->get_Entities() != nullptr ? objectManager->get_Entities()->get_Count() : 0)
                                        + " d2="
                                        + std::to_string(objectManager != nullptr && objectManager->get_Drawables2D() != nullptr ? objectManager->get_Drawables2D()->get_Count() : 0)
                                        + " d3="
                                        + std::to_string(objectManager != nullptr && objectManager->get_Drawables3D() != nullptr ? objectManager->get_Drawables3D()->get_Count() : 0)
                                        + " cam="
                                        + std::to_string(objectManager != nullptr && objectManager->get_Cameras() != nullptr ? objectManager->get_Cameras()->get_Count() : 0)
                                        + " st="
                                        + (sceneManager != nullptr ? sceneManager->get_LastTraceStage() : std::string("null"))
                                        + " sl="
                                        + (EngineCore->get_SceneLoadService() != nullptr ? EngineCore->get_SceneLoadService()->get_LastTraceStage() : std::string("null")));
                                    PresentBootLogHistoryToDebugConsole();
                                    gsKit_sync_flip(GsGlobal);
                                    while (true) {
                                    }
                                }
                                loggedFirstUpdateComplete = true;
                            }
                        } else {
                            if (!loggedFirstUpdateComplete) {
                                HostLogOnly(std::string("frame update diagnostic mode=") + ResolveUpdatePhaseDiagnosticModeName(ActiveUpdatePhaseDiagnosticMode));
                                loggedFirstUpdateComplete = true;
                            }

                            if (ActiveUpdatePhaseDiagnosticMode == UpdatePhaseDiagnosticMode::InputEarlyOnly) {
                                ::InputSystem* inputSystem = EngineCore->get_Input();
                                if (inputSystem != nullptr) {
                                    inputSystem->EarlyUpdate();
                                }
                            } else if (ActiveUpdatePhaseDiagnosticMode == UpdatePhaseDiagnosticMode::InputLateOnly) {
                                ::InputSystem* inputSystem = EngineCore->get_Input();
                                if (inputSystem != nullptr) {
                                    inputSystem->Update();
                                }
                            } else if (ActiveUpdatePhaseDiagnosticMode == UpdatePhaseDiagnosticMode::InputOnly) {
                                ::InputSystem* inputSystem = EngineCore->get_Input();
                                if (inputSystem != nullptr) {
                                    inputSystem->EarlyUpdate();
                                    inputSystem->Update();
                                }
                            } else if (ActiveUpdatePhaseDiagnosticMode == UpdatePhaseDiagnosticMode::AllManual) {
                                ::InputSystem* inputSystem = EngineCore->get_Input();
                                if (inputSystem != nullptr) {
                                    inputSystem->EarlyUpdate();
                                }

                                ::FPSComponent::RecordUpdateFrame();
                                ::DebugComponent::RecordUpdateFrame();

                                ::ObjectManager* objectManager = EngineCore->get_ObjectManager();
                                if (objectManager != nullptr) {
                                    objectManager->Update();
                                }

                                ::IPhysicsRuntime* physicsRuntime = EngineCore->get_PhysicsRuntime();
                                ::PhysicsFixedStepScheduler* physicsScheduler = EngineCore->get_PhysicsScheduler();
                                if (physicsRuntime != nullptr && physicsScheduler != nullptr) {
                                    physicsScheduler->AddElapsedSeconds(1.0 / 60.0);
                                    while (physicsScheduler->TryConsumeStep()) {
                                        physicsRuntime->Step(physicsScheduler->StepSeconds);
                                    }
                                }

                                if (inputSystem != nullptr) {
                                    inputSystem->Update();
                                }

                                ::PointerInteractionSystem* pointerInteractionSystem = EngineCore->get_PointerInteractionSystem();
                                if (pointerInteractionSystem != nullptr) {
                                    pointerInteractionSystem->Update();
                                }
                            } else if (ActiveUpdatePhaseDiagnosticMode == UpdatePhaseDiagnosticMode::BackendCaptureOnly) {
                                if (EngineInputBackend != nullptr) {
                                    EngineInputBackend->CaptureFrame();
                                }
                            } else if (ActiveUpdatePhaseDiagnosticMode == UpdatePhaseDiagnosticMode::FrameStatsOnly) {
                                ::FPSComponent::RecordUpdateFrame();
                                ::DebugComponent::RecordUpdateFrame();
                            } else if (ActiveUpdatePhaseDiagnosticMode == UpdatePhaseDiagnosticMode::ObjectManagerOnly) {
                                ::ObjectManager* objectManager = EngineCore->get_ObjectManager();
                                if (objectManager != nullptr) {
                                    objectManager->Update();
                                }
                            } else if (ActiveUpdatePhaseDiagnosticMode == UpdatePhaseDiagnosticMode::PhysicsOnly) {
                                if (EngineCore != nullptr) {
                                    ::IPhysicsRuntime* physicsRuntime = EngineCore->get_PhysicsRuntime();
                                    ::PhysicsFixedStepScheduler* physicsScheduler = EngineCore->get_PhysicsScheduler();
                                    if (physicsRuntime != nullptr && physicsScheduler != nullptr) {
                                        physicsScheduler->AddElapsedSeconds(1.0 / 60.0);
                                        while (physicsScheduler->TryConsumeStep()) {
                                            physicsRuntime->Step(physicsScheduler->StepSeconds);
                                        }
                                    }
                                }
                            } else if (ActiveUpdatePhaseDiagnosticMode == UpdatePhaseDiagnosticMode::PointerOnly) {
                                ::PointerInteractionSystem* pointerInteractionSystem = EngineCore->get_PointerInteractionSystem();
                                if (pointerInteractionSystem != nullptr) {
                                    pointerInteractionSystem->Update();
                                }
                            }
                        }
                    } catch (Exception* exception) {
                        BootLogRuntimeException("frame update", exception, EngineCore, false);
                        delete exception;
                        while (true) {
                        }
                    } catch (const std::exception& exception) {
                        BootLogRuntimeException("frame update", exception, EngineCore, false);
                        while (true) {
                        }
                    } catch (...) {
                        BootLogUnknownRuntimeException("frame update", EngineCore, false);
                        while (true) {
                        }
                    }
                }
                frameUpdateEndTicks = std::clock();
                if (EnableFrameHeapPhaseDiagnostics) {
                    frameHeapAfterUpdateBytes = static_cast<long>(mallinfo().uordblks);
                    frameHeapAfterDraw3dBytes = frameHeapAfterUpdateBytes;
                    frameHeapAfterDraw2dBytes = frameHeapAfterUpdateBytes;
                }
                if (EnableFrameBoundaryHeartbeatDiagnostics) {
                    BootLog(std::string("frame heartbeat=") + std::to_string(frameHeartbeat) + " stage=AfterUpdate");
                }

                const u64 clearColor = ResolveFrameClearColor(EngineCore);
                gsKit_clear(GsGlobal, clearColor);
                gsKit_set_test(GsGlobal, GS_ATEST_OFF);
                gsKit_set_primalpha(GsGlobal, GS_SETREG_ALPHA(0, 0, 0, 0, 0), 0);
                GsGlobal->PrimAlphaEnable = GS_SETTING_OFF;
                gsKit_queue_exec(GsGlobal);

                if (EnableCubeTriangle3dDiagnostics) {
                    DrawCubeTriangle3dDiagnosticsFrame(GsGlobal);
                    gsKit_queue_exec(GsGlobal);
                    gsKit_sync_flip(GsGlobal);
                    BootLog("cube triangle 3d diagnostic halt");
                    while (true) {
                    }
                }

                if (EnableCubeTriangle2dDiagnostics) {
                    DrawCubeTriangle2dDiagnosticsFrame(GsGlobal);
                    gsKit_queue_exec(GsGlobal);
                    gsKit_sync_flip(GsGlobal);
                    BootLog("cube triangle 2d diagnostic halt");
                    while (true) {
                    }
                }

                if (EnableCubeSpriteDiagnostics) {
                    DrawCubeSpriteDiagnosticsFrame(GsGlobal);
                    gsKit_queue_exec(GsGlobal);
                    gsKit_sync_flip(GsGlobal);
                    BootLog("cube sprite diagnostic halt");
                    while (true) {
                    }
                }

                if (EngineCore != nullptr) {
                    try {
                        if (EnableCubeRuntimeDiagnostics
                            && !CubeFrameBoundaryCheckpointLogged
                            && IsCubeRuntimeDiagnosticsSceneActive(EngineCore)) {
                            CubeFrameBoundaryCheckpointLogged = true;
                            BootLog("cube frame checkpoint: before EngineCore->Draw");
                        }
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                        benchmarkPhases.PreDrawEnd=BenchmarkReadUs();
                        benchmarkPhases.Draw3DStart=benchmarkPhases.PreDrawEnd;
#endif
                        EngineCore->Draw();
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                        benchmarkPhases.Draw3DEnd=BenchmarkReadUs();
                        benchmarkSubmission.Draw3DReturned=true;
                        benchmarkSubmission.Triangles=RenderManager3DBackend.GetLastSubmittedTriangleCount();
#endif
                        if (EnableCubeRuntimeDiagnostics
                            && !CubeFrameDrawReturnedLogged
                            && IsCubeRuntimeDiagnosticsSceneActive(EngineCore)) {
                            CubeFrameDrawReturnedLogged = true;
                            BootLog("cube frame checkpoint: after EngineCore->Draw");
                        }
                        if (!loggedFirstDrawComplete) {
                            BootLog("first draw completed");
                            loggedFirstDrawComplete = true;
                        }
                    } catch (Exception* exception) {
                        BootLogRuntimeException("frame draw3d", exception, EngineCore, true);
                        delete exception;
                        while (true) {
                        }
                    } catch (const std::exception& exception) {
                        BootLogRuntimeException("frame draw3d", exception, EngineCore, true);
                        while (true) {
                        }
                    } catch (...) {
                        BootLogUnknownRuntimeException("frame draw3d", EngineCore, true);
                        while (true) {
                        }
                    }
                    if (EnableFrameBoundaryHeartbeatDiagnostics) {
                        BootLog(std::string("frame heartbeat=") + std::to_string(frameHeartbeat) + " stage=AfterDraw3d");
                    }
                    frameDraw3dEndTicks = std::clock();
                    if (EnableFrameHeapPhaseDiagnostics) {
                        frameHeapAfterDraw3dBytes = static_cast<long>(mallinfo().uordblks);
                        frameHeapAfterDraw2dBytes = frameHeapAfterDraw3dBytes;
                    }

                    // VU opaque rendering emits GIF work through VIF1. Complete VIF1 first so the
                    // following GIF drain measures work the VU actually submitted, not an idle GIF channel.
                    if (EnableCubeRuntimeDiagnostics
                        && !CubeFrameGifWaitBeginLogged
                        && IsCubeRuntimeDiagnosticsSceneActive(EngineCore)) {
                        CubeFrameGifWaitBeginLogged = true;
                        BootLog("cube frame checkpoint: before dma_channel_wait(DMA_CHANNEL_VIF1)");
                    }
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                    benchmarkPhases.VifStart=BenchmarkReadUs();
#endif
                    dma_channel_wait(DMA_CHANNEL_VIF1, 0);
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                    benchmarkPhases.VifEnd=BenchmarkReadUs();
#endif
                    frameVifWaitEndTicks = std::clock();
                    RenderManager3DBackend.SetLastVifDrainMilliseconds(
                        ResolveMillisecondsFromClockTicks(frameDraw3dEndTicks, frameVifWaitEndTicks));
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                    benchmarkPhases.GifStart=BenchmarkReadUs();
#endif
                    dma_channel_wait(DMA_CHANNEL_GIF, 0);
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                    benchmarkPhases.GifEnd=BenchmarkReadUs();
#endif
                    if (EnableCubeRuntimeDiagnostics
                        && !CubeFrameGifWaitEndLogged
                        && IsCubeRuntimeDiagnosticsSceneActive(EngineCore)) {
                        CubeFrameGifWaitEndLogged = true;
                        BootLog("cube frame checkpoint: after dma_channel_wait(DMA_CHANNEL_GIF)");
                    }
                    frameGifWaitEndTicks = std::clock();
                    RenderManager3DBackend.SetLastGifDrainMilliseconds(
                        ResolveMillisecondsFromClockTicks(frameVifWaitEndTicks, frameGifWaitEndTicks));
                    if (EnableFrameBoundaryHeartbeatDiagnostics) {
                        BootLog(std::string("frame heartbeat=") + std::to_string(frameHeartbeat) + " stage=AfterVifWait");
                    }

                    if (EnableCubeRuntimeDiagnostics
                        && !CubeDiagnosticsShown
                        && !CubeRuntimeDiagnosticsCompleted
                        && ShouldCaptureCubeRuntimeDiagnostics(EngineCore->get_SceneManager())
                        && RenderManager3DBackend.GetLastProxyCount() > 0u) {
                        CubeDiagnosticsShown = true;
                        scr_clear();
                        BootLog(
                            "cube runtime counts: proxies="
                            + std::to_string(RenderManager3DBackend.GetLastProxyCount())
                            + " opaqueWorld="
                            + std::to_string(RenderManager3DBackend.GetLastOpaqueWorldCount())
                            + " opaqueDynamic="
                            + std::to_string(RenderManager3DBackend.GetLastOpaqueDynamicCount())
                            + " alphaWorld="
                            + std::to_string(RenderManager3DBackend.GetLastAlphaWorldCount())
                            + " alphaDynamic="
                            + std::to_string(RenderManager3DBackend.GetLastAlphaDynamicCount()));
                        BootLog(
                            "cube runtime rejects: missingMaterial="
                            + std::to_string(RenderManager3DBackend.GetLastVuRejectedMissingMaterialCount())
                            + " missingModel="
                            + std::to_string(RenderManager3DBackend.GetLastVuRejectedMissingModelCount())
                            + " missingPackedModel="
                            + std::to_string(RenderManager3DBackend.GetLastVuRejectedMissingPackedModelCount())
                            + " clip="
                            + std::to_string(RenderManager3DBackend.GetLastClipRejectCount())
                            + " projection="
                            + std::to_string(RenderManager3DBackend.GetLastProjectionRejectCount())
                            + " cull="
                            + std::to_string(RenderManager3DBackend.GetLastCullRejectCount()));
                        BootLog(
                            "cube runtime checkpoint: after draw phase="
                            + std::to_string(RenderManager3DBackend.GetLastVuPacketPhase())
                            + " packetBytes="
                            + std::to_string(RenderManager3DBackend.GetLastVuPacketByteCount())
                            + " submitted="
                            + std::to_string(RenderManager3DBackend.GetLastSubmittedTriangleCount()));
                        BootLog(
                            "cube draw returned: viewport="
                            + FormatFloat4(RenderManager3DBackend.GetLastResolvedViewport())
                            + " screenBounds="
                            + FormatFloat4(RenderManager3DBackend.GetLastSubmittedScreenBounds()));
                        BootLog(
                            "cube draw returned: screenBounds="
                            + FormatFloat4(RenderManager3DBackend.GetLastSubmittedScreenBounds())
                            + " triA="
                            + FormatFloat4(RenderManager3DBackend.GetLastSubmittedTriangleBoundsA())
                            + " triB="
                            + FormatFloat4(RenderManager3DBackend.GetLastSubmittedTriangleBoundsB()));
                        BootLog(
                            "cube draw returned: triA0="
                            + FormatFloat4(RenderManager3DBackend.GetLastSubmittedTriangleVertexA0())
                            + " triA1="
                            + FormatFloat4(RenderManager3DBackend.GetLastSubmittedTriangleVertexA1())
                            + " triA2="
                            + FormatFloat4(RenderManager3DBackend.GetLastSubmittedTriangleVertexA2()));
                        BootLog(
                            "cube draw returned: triB0="
                            + FormatFloat4(RenderManager3DBackend.GetLastSubmittedTriangleVertexB0())
                            + " triB1="
                            + FormatFloat4(RenderManager3DBackend.GetLastSubmittedTriangleVertexB1())
                            + " triB2="
                            + FormatFloat4(RenderManager3DBackend.GetLastSubmittedTriangleVertexB2()));
                        if (EnableCubeRuntimeDiagnosticImmediateHalt) {
                            BootLog("cube runtime checkpoint: diagnostic halt after draw");
                            while (true) {
                            }
                        }
                    }
                    if (EnableCubeRuntimeDiagnostics
                        && ShouldCaptureCubeRuntimeDiagnostics(EngineCore->get_SceneManager())) {
                        PublishCubeRuntimeOverlayMetrics(RenderManager3DBackend);
                    }

                    if (EngineCore->get_ObjectManager() != nullptr &&
                        EngineCore->get_ObjectManager()->get_Drawables2D() != nullptr) {
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                        benchmarkPhases.Draw2DStart=BenchmarkReadUs();
#endif
                        const int32_t previousZBuffering = GsGlobal->ZBuffering;
                        GsGlobal->ZBuffering = GS_SETTING_OFF;
                        gsKit_set_test(GsGlobal, GS_ZTEST_OFF);

                        try {
                            EngineRenderManager2D->Draw();
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                            benchmarkSubmission.Draw2DReturned=true;
#endif
                            GsGlobal->ZBuffering = previousZBuffering;
                            if (GsGlobal->ZBuffering == GS_SETTING_ON) {
                                gsKit_set_test(GsGlobal, GS_ZTEST_ON);
                            } else {
                                gsKit_set_test(GsGlobal, GS_ZTEST_OFF);
                            }
                        } catch (Exception* exception) {
                            BootLogRuntimeException("frame draw2d", exception, EngineCore, false);
                            delete exception;
                            while (true) {
                            }
                        } catch (const std::exception& exception) {
                            BootLogRuntimeException("frame draw2d", exception, EngineCore, false);
                            while (true) {
                            }
                        } catch (...) {
                            BootLogUnknownRuntimeException("frame draw2d", EngineCore, false);
                            while (true) {
                            }
                        }

#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                        benchmarkPhases.Draw2DEnd=BenchmarkReadUs();
#endif
                        if (!FirstFramePresentCheckpointLogged) {
                            BootLog("P0 after draw2d");
                        }
                    }
                }
                if (EnableFrameBoundaryHeartbeatDiagnostics) {
                    BootLog(std::string("frame heartbeat=") + std::to_string(frameHeartbeat) + " stage=AfterDraw2d");
                }
                if (frameGifWaitEndTicks == frameUpdateStartTicks) {
                    frameGifWaitEndTicks = std::clock();
                }
                frameDrawEndTicks = std::clock();
                if (EnableFrameHeapPhaseDiagnostics) {
                    frameHeapAfterDraw2dBytes = static_cast<long>(mallinfo().uordblks);
                }

                try {
                    if (!FirstFramePresentCheckpointLogged) {
                        BootLog("P1 before queue_exec");
                    }
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                    benchmarkPhases.SubmitStart=BenchmarkReadUs();
#endif
                    gsKit_queue_exec(GsGlobal);
                    if (!FirstFramePresentCheckpointLogged) {
                        BootLog("P2 after queue_exec");
                    }
                    gsKit_finish();
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                    benchmarkPhases.SubmitEnd=BenchmarkReadUs();
                    benchmark.End(BenchmarkSceneReady(EngineCore),benchmarkPhases.SubmitEnd,benchmarkPhases,benchmarkSubmission);
#endif
                    gsKit_display_buffer(GsGlobal);
                    GsGlobal->ActiveBuffer ^= 1;
                    gsKit_setactive(GsGlobal);
#if HE_PS2_BENCHMARK_BASELINE || HE_PS2_BENCHMARK_TRACE
                    benchmark.MarkSubmissionReturned(BenchmarkAppFrameId,reinterpret_cast<std::uintptr_t>(EngineCore),static_cast<std::uint32_t>(GsGlobal->ActiveBuffer));
#endif
                    if (!FirstFramePresentCheckpointLogged) {
                        BootLog("P3 after double-buffer present");
                        FirstFramePresentCheckpointLogged = true;
                    }
                } catch (Exception* exception) {
                    BootLogRuntimeException("frame present", exception, EngineCore, false);
                    delete exception;
                    while (true) {
                    }
                } catch (const std::exception& exception) {
                    BootLogRuntimeException("frame present", exception, EngineCore, false);
                    while (true) {
                    }
                } catch (...) {
                    BootLogUnknownRuntimeException("frame present", EngineCore, false);
                    while (true) {
                    }
                }
                framePresentEndTicks = std::clock();
                if (EnableFrameHeapPhaseDiagnostics) {
                    const long frameHeapEndBytes = static_cast<long>(mallinfo().uordblks);
                    FrameHeapPhaseUpdateBytes += frameHeapAfterUpdateBytes - frameHeapStartBytes;
                    FrameHeapPhaseDraw3dBytes += frameHeapAfterDraw3dBytes - frameHeapAfterUpdateBytes;
                    FrameHeapPhaseDraw2dBytes += frameHeapAfterDraw2dBytes - frameHeapAfterDraw3dBytes;
                    FrameHeapPhasePresentBytes += frameHeapEndBytes - frameHeapAfterDraw2dBytes;
                    FrameHeapPhasePreviousFrameEndHeapBytes = frameHeapEndBytes;
                    FrameHeapPhaseFrameCount += 1;
                    if (FrameHeapPhaseFrameCount >= FrameHeapPhaseSampleFrameCount) {
                        HostLogOnly(
                            std::string("heap phase frames=") + std::to_string(FrameHeapPhaseFrameCount)
                            + " update=" + std::to_string(FrameHeapPhaseUpdateBytes)
                            + " draw3d=" + std::to_string(FrameHeapPhaseDraw3dBytes)
                            + " draw2d=" + std::to_string(FrameHeapPhaseDraw2dBytes)
                            + " present=" + std::to_string(FrameHeapPhasePresentBytes)
                            + " between=" + std::to_string(FrameHeapPhaseBetweenFramesBytes));
                        FrameHeapPhaseUpdateBytes = 0;
                        FrameHeapPhaseDraw3dBytes = 0;
                        FrameHeapPhaseDraw2dBytes = 0;
                        FrameHeapPhasePresentBytes = 0;
                        FrameHeapPhaseBetweenFramesBytes = 0;
                        FrameHeapPhaseFrameCount = 0;
                    }
                }
                if (EnableFrameBoundaryHeartbeatDiagnostics) {
                    BootLog(std::string("frame heartbeat=") + std::to_string(frameHeartbeat) + " stage=AfterPresent");
                }
                if (FrameTimingOverlayPending) {
                    FrameTimingOverlayPresented = true;
                }
                RecordRenderManagerTimingSample(RenderManager3DBackend);
                RecordFrameTimingSample(
                    RenderManager3DBackend,
                    ResolveSecondsFromClockTicks(frameUpdateStartTicks, frameUpdateEndTicks),
                    ResolveSecondsFromClockTicks(frameUpdateEndTicks, frameDraw3dEndTicks),
                    ResolveSecondsFromClockTicks(frameDraw3dEndTicks, frameGifWaitEndTicks),
                    ResolveSecondsFromClockTicks(frameGifWaitEndTicks, frameDrawEndTicks),
                    ResolveSecondsFromClockTicks(frameUpdateEndTicks, frameDrawEndTicks),
                    ResolveSecondsFromClockTicks(frameDrawEndTicks, framePresentEndTicks),
                    EngineCore != nullptr ? EngineCore->get_LastPhysicsUpdateMilliseconds() : 0.0);
                RecordMemoryDiagnosticsSample(EngineCore, framePresentEndTicks);
                ApplyPlatformPerformanceOverlayRows(EngineCore);
                if (EnableCubeRuntimeDiagnostics && CubeDiagnosticsShown && !CubeRuntimeDiagnosticsCompleted) {
                    if (!CubeRuntimeDiagnosticWatchActive) {
                        CubeRuntimeDiagnosticWatchActive = true;
                        CubeRuntimeDiagnosticWatchStartTicks = framePresentEndTicks;
                        BootLog("cube frame presented; watching for 5 seconds");
                    } else if (ResolveSecondsFromClockTicks(CubeRuntimeDiagnosticWatchStartTicks, framePresentEndTicks) >= CubeRuntimeDiagnosticWatchSeconds) {
                        CubeRuntimeDiagnosticsCompleted = true;
                        BootLog("cube frame presented; watch window complete");
                    }
                }
                if (EnableFrameTimingDiagnostics &&
                    EnableFrameTimingDiagnosticHalt &&
                    FrameTimingSampleCompleted &&
                    FrameTimingOverlayPresented) {
                    FrameTimingOverlayPending = false;
                    while (true) {
                    }
                }
            } catch (Exception* exception) {
                BootLogRuntimeException("frame", exception, EngineCore, false);
                delete exception;
                while (true) {
                }
            } catch (const std::exception& exception) {
                BootLogRuntimeException("frame", exception, EngineCore, false);
                while (true) {
                }
            } catch (...) {
                BootLogUnknownRuntimeException("frame", EngineCore, false);
                while (true) {
                }
            }
        }
    }

    std::string Ps2BootHost::ResolveApplicationDirectoryPath() const {
        return "cdrom0:\\";
    }
}
