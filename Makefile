PS2DEV ?= /usr/local/ps2dev
PS2SDK ?= $(PS2DEV)/ps2sdk
GSKIT ?= $(PS2DEV)/gsKit
HELENGINE_CORE_CPP_ROOT ?=
# Opt-in log-only sampling of the existing host frame timing diagnostics.
PS2_MENU_BENCHMARK ?= 0
ifneq ($(PS2_MENU_BENCHMARK),0)
ifneq ($(PS2_MENU_BENCHMARK),1)
$(error PS2_MENU_BENCHMARK must be 0 or 1)
endif
endif
PKG_CONFIG ?= pkg-config
GSKIT_CFLAGS := $(shell $(PKG_CONFIG) --cflags gsKit 2>/dev/null)
GSKIT_LIBS := $(shell $(PKG_CONFIG) --libs gsKit 2>/dev/null)

ifeq ($(strip $(HELENGINE_CORE_CPP_ROOT)),)
ifneq ($(strip $(filter-out clean ps2-rendering-tests ps2-video-mode-tests,$(MAKECMDGOALS))),)
$(error HELENGINE_CORE_CPP_ROOT must point at the generated helengine.core C++ output folder)
endif
endif

# Explicit private benchmark builds; ordinary defaults leave compilation unchanged.
PS2_BENCHMARK_BASELINE ?= 0
PS2_BENCHMARK_TRACE ?= 0
ifneq ($(filter-out 0 1,$(PS2_BENCHMARK_BASELINE) $(PS2_BENCHMARK_TRACE)),)
$(error PS2 benchmark mode flags must be 0 or 1)
endif
ifeq ($(PS2_BENCHMARK_BASELINE)$(PS2_BENCHMARK_TRACE),11)
$(error PS2 benchmark modes are mutually exclusive)
endif
ifneq ($(filter 1,$(PS2_BENCHMARK_BASELINE) $(PS2_BENCHMARK_TRACE)),)
ifneq ($(PS2_MENU_BENCHMARK),0)
$(error PS2 benchmark protocol cannot enable legacy aggregate profiling)
endif
# Validate before passing values through shell/compiler command lines.
ps2_benchmark_remove_chars = $(if $(strip $(2)),$(call ps2_benchmark_remove_chars,$(subst $(firstword $(2)),,$(1)),$(wordlist 2,999,$(2))),$(1))
PS2_BENCHMARK_TOKEN_CHARS := A B C D E F G H I J K L M N O P Q R S T U V W X Y Z a b c d e f g h i j k l m n o p q r s t u v w x y z 0 1 2 3 4 5 6 7 8 9 _ . -
PS2_BENCHMARK_DIGITS := 0 1 2 3 4 5 6 7 8 9
define ps2_benchmark_require_token
$(if $(strip $($(1))),,$(error Missing $(1)))
$(if $(call ps2_benchmark_remove_chars,$($(1)),$(PS2_BENCHMARK_TOKEN_CHARS)),$(error Invalid $(1)))
$(if $(filter yes,$(shell test $$(printf '%s' '$($(1))' | wc -c) -le 80 && echo yes)),,$(error Overlong $(1)))
endef
define ps2_benchmark_require_uint
$(if $(strip $($(1))),,$(error Missing $(1)))
$(if $(call ps2_benchmark_remove_chars,$($(1)),$(PS2_BENCHMARK_DIGITS)),$(error Invalid $(1)))
$(if $(filter yes,$(shell test '$($(1))' -ge $(2) 2>/dev/null && test '$($(1))' -le $(3) 2>/dev/null && echo yes)),,$(error Out-of-range $(1)))
endef
$(foreach name,CAPTURE_ID SCENE SCENE_GUID,$(eval $(call ps2_benchmark_require_token,PS2_BENCHMARK_$(name))))
$(eval $(call ps2_benchmark_require_uint,PS2_BENCHMARK_ITERATION,0,4294967295))
$(eval $(call ps2_benchmark_require_uint,PS2_BENCHMARK_WARMUP_FRAMES,0,30))
$(eval $(call ps2_benchmark_require_uint,PS2_BENCHMARK_MEASURED_FRAMES,1,$(if $(filter 1,$(PS2_BENCHMARK_TRACE)),3,30)))
PS2_BENCHMARK_FEATURE_CONFIG := $(HELENGINE_CORE_CPP_ROOT)/helcpp_config.hpp
ifeq ($(wildcard $(PS2_BENCHMARK_FEATURE_CONFIG)),)
$(error PS2 benchmark requires generated helcpp_config.hpp at HELENGINE_CORE_CPP_ROOT)
endif
PS2_BENCHMARK_GENERATED_PROFILER := $(shell awk '$$1 == "#define" && $$2 == "HE_CPP_FEATURE_RUNTIME_PROFILER" { print $$3 }' '$(PS2_BENCHMARK_FEATURE_CONFIG)')
ifneq ($(PS2_BENCHMARK_GENERATED_PROFILER),$(PS2_BENCHMARK_TRACE))
$(error PS2 benchmark mode mismatches generated runtime_profiler feature)
endif
PS2_BENCHMARK_CPPFLAGS := \
 -DHE_PS2_BENCHMARK_BASELINE=$(PS2_BENCHMARK_BASELINE) \
 -DHE_PS2_BENCHMARK_TRACE=$(PS2_BENCHMARK_TRACE) \
 -DHE_PS2_BENCHMARK_CAPTURE_ID='"$(PS2_BENCHMARK_CAPTURE_ID)"' \
 -DHE_PS2_BENCHMARK_SCENE='"$(PS2_BENCHMARK_SCENE)"' \
 -DHE_PS2_BENCHMARK_SCENE_GUID='"$(PS2_BENCHMARK_SCENE_GUID)"' \
 -DHE_PS2_BENCHMARK_ITERATION=$(PS2_BENCHMARK_ITERATION) \
 -DHE_PS2_BENCHMARK_WARMUP_FRAMES=$(PS2_BENCHMARK_WARMUP_FRAMES) \
 -DHE_PS2_BENCHMARK_MEASURED_FRAMES=$(PS2_BENCHMARK_MEASURED_FRAMES)
endif

BUILD_DIR ?= build
TARGET ?= $(BUILD_DIR)/helengine_ps2.elf
SOURCE_DIR := src
HOST_DEBUGGER_DIR := tools/ps2-host-debugger
HOST_DEBUGGER_BUILD_DIR := $(HOST_DEBUGGER_DIR)/build
HOST_DEBUGGER_TARGET := $(HOST_DEBUGGER_DIR)/bin/ps2-host-debugger.exe
HOST_GENERATED_CORE_STAGE_ROOT := $(HOST_DEBUGGER_BUILD_DIR)/generated-core
HOST_GENERATED_CORE_STAGE_STAMP := $(HOST_GENERATED_CORE_STAGE_ROOT)/.prepared
GENERATED_CORE_STAGE_ROOT := $(BUILD_DIR)/generated-core
GENERATED_CORE_STAGE_STAMP := $(GENERATED_CORE_STAGE_ROOT)/.prepared
GENERATED_CORE_STAGE_INPUTS = $(shell find $(HELENGINE_CORE_CPP_ROOT) -type f | sort)
PS2_SOURCES := \
	$(SOURCE_DIR)/main.cpp \
	$(SOURCE_DIR)/platform/ps2/Ps2InputBackend.cpp \
	$(SOURCE_DIR)/platform/ps2/Ps2DiscFileSystem.cpp \
	$(SOURCE_DIR)/platform/ps2/Ps2DiscContentStreamSource.cpp \
	$(SOURCE_DIR)/platform/ps2/Ps2NativeFileSupport.cpp \
	$(SOURCE_DIR)/platform/ps2/Ps2VideoModeBootRecordReader.cpp \
	$(SOURCE_DIR)/platform/ps2/Ps2BootHost.cpp \
	$(SOURCE_DIR)/platform/ps2/audio/Ps2AudioBackend.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/Ps2FramePlan.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/Ps2FramePlanner.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/Ps2NativeTextureLayout.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/Ps2NativeTextureUpload.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/Ps2RenderManager3D.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/Ps2RenderProxy.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/Ps2RuntimeMaterial.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/Ps2RuntimeModel.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuPackedModel.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuNearPlaneSliceClassifier.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuOpaqueBatchBuilder.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuOpaqueUntexturedSetupBuilder.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuProgramRegistry.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuGifStateEncoder.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuTexturedPacketCache.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuTexturedClipPolygon.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuTexturedTriangleClipper.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuClippedTexturedTriangleFan.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuClippedTexturedBatch.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuClippedTexturedBatchBuilder.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuVifPacketBuilder.cpp
ifeq ($(PS2_MENU_BENCHMARK),1)
PS2_SOURCES += $(SOURCE_DIR)/platform/ps2/Ps2RenderCommandCpuProfileSink.cpp
PS2_SOURCES += $(SOURCE_DIR)/platform/ps2/Ps2PlaybackCpuProfile.cpp
endif
ifeq ($(PS2_BENCHMARK_TRACE),1)
PS2_SOURCES += $(SOURCE_DIR)/platform/ps2/profiling/Ps2BenchmarkCpuProfileSink.cpp
endif
VU_PROGRAM_SOURCES := \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/programs/Ps2OpaqueDraw3D.vsm \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/programs/Ps2OpaqueTexturedDraw3D.vsm \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/programs/Ps2OpaqueTexturedPretransformedDraw3D.vsm
VU_PROGRAM_OBJECTS := \
	$(BUILD_DIR)/platform/ps2/rendering/vu/programs/Ps2OpaqueDraw3D.o \
	$(BUILD_DIR)/platform/ps2/rendering/vu/programs/Ps2OpaqueTexturedDraw3D.o \
	$(BUILD_DIR)/platform/ps2/rendering/vu/programs/Ps2OpaqueTexturedPretransformedDraw3D.o
IRX_EMBED_SOURCES := \
	$(SOURCE_DIR)/platform/ps2/audio/irx/audsrv.irx-em \
	$(SOURCE_DIR)/platform/ps2/audio/irx/libsd.irx-em
IRX_EMBED_OBJECTS := \
	$(patsubst $(SOURCE_DIR)/%.irx-em,$(BUILD_DIR)/%.o,$(IRX_EMBED_SOURCES))
OBJECTS := \
	$(patsubst $(SOURCE_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(PS2_SOURCES)) \
	$(IRX_EMBED_OBJECTS) \
	$(VU_PROGRAM_OBJECTS) \
	$(BUILD_DIR)/generated/runtime/runtime_startup_manifest.o \
	$(BUILD_DIR)/generated/runtime/runtime_scene_catalog_manifest.o \
	$(BUILD_DIR)/generated/runtime/runtime_code_module_manifest.o \
	$(BUILD_DIR)/generated/runtime/runtime_ps2_asset_path_manifest.o \
	$(BUILD_DIR)/generated/helengine_core_amalgamated.o

CXX := mips64r5900el-ps2-elf-g++
AS := mips64r5900el-ps2-elf-as
STRIP := mips64r5900el-ps2-elf-strip
EE_DVP := dvp-as
HOST_CXX ?= g++

CPPFLAGS := \
	-D_EE \
	-DHE_PS2_MENU_BENCHMARK=$(PS2_MENU_BENCHMARK) \
	-I$(SOURCE_DIR) \
	-I$(PS2SDK)/ee/include \
	-I$(PS2SDK)/common/include \
	-I$(PS2SDK)/ports/include \
	-I$(GENERATED_CORE_STAGE_ROOT) \
	$(GSKIT_CFLAGS)

CPPFLAGS += $(PS2_BENCHMARK_CPPFLAGS)

CXXFLAGS := \
	-std=gnu++20 \
	-O2 \
	-Wall \
	-Wextra \
	-Wno-unused-parameter \
	-MMD \
	-MP

HOST_CPPFLAGS := \
	-I$(SOURCE_DIR) \
	-I$(HOST_GENERATED_CORE_STAGE_ROOT) \
	-I$(HOST_DEBUGGER_DIR)

HOST_CXXFLAGS := \
	-std=gnu++20 \
	-O0 \
	-g \
	-Wall \
	-Wextra \
	-Wno-unused-parameter

PS2_RENDERING_TEST_TARGET := $(BUILD_DIR)/tests/ps2-vu-textured-clipper-tests
PS2_RENDERING_TEST_SOURCES := \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuTexturedClipPolygon.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuTexturedTriangleClipper.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuClippedTexturedTriangleFan.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuClippedTexturedBatch.cpp \
	tests/native/Ps2VuTexturedTriangleClipperTests.cpp

PS2_VIDEO_MODE_TEST_TARGET := $(BUILD_DIR)/tests/ps2-video-mode-tests
PS2_VIDEO_MODE_TEST_SOURCES := \
	$(SOURCE_DIR)/platform/ps2/Ps2VideoModeBootRecordReader.cpp \
	tests/native/Ps2VideoModeBootRecordTests.cpp

PS2_TEXTURED_QUAD_GEOMETRY_TEST_TARGET := $(BUILD_DIR)/tests/ps2-textured-quad-geometry-tests
PS2_TEXTURED_QUAD_PRIMITIVE_TEST_TARGET := $(BUILD_DIR)/tests/ps2-textured-quad-primitive-tests

LDFLAGS := \
	-T$(PS2SDK)/ee/startup/linkfile \
	-L$(PS2SDK)/ee/lib \
	-L$(PS2SDK)/common/lib \
	-L$(PS2SDK)/ports/lib \
	-Wl,-zmax-page-size=128

LDLIBS := \
	-latomic \
	-lstdc++ \
	-lkernel \
	-lpad \
	-ldebug \
	-laudsrv \
	-lpatches \
	$(GSKIT_LIBS) \
	-lmath3d \
	-ldraw \
	-lpacket2 \
	-ldma \
	-lgraph

NATIVE_CONFIG_FINGERPRINT := $(shell { $(CXX) --version 2>/dev/null | head -1; $(AS) --version 2>/dev/null | head -1; $(EE_DVP) --version 2>/dev/null | head -1; sha256sum Dockerfile 2>/dev/null; printf '%s\n' '$(CPPFLAGS)' '$(CXXFLAGS)' '$(LDFLAGS)' '$(LDLIBS)' '$(GSKIT_CFLAGS)' '$(GSKIT_LIBS)'; } | sha256sum | cut -d ' ' -f 1)
NATIVE_CONFIG_STAMP := $(BUILD_DIR)/.native-config

HOST_DEBUGGER_SOURCES := \
	$(HOST_DEBUGGER_DIR)/main.cpp \
	$(HOST_DEBUGGER_DIR)/Ps2HostDebugSession.cpp \
	$(HOST_DEBUGGER_DIR)/Ps2HostFileSystem.cpp \
	$(HOST_DEBUGGER_DIR)/Ps2HostRenderManager3D.cpp \
	$(HOST_DEBUGGER_DIR)/Ps2HostRenderManager2D.cpp \
	$(HOST_DEBUGGER_DIR)/Ps2HostInputBackend.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/Ps2FramePlan.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/Ps2FramePlanner.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/Ps2RenderProxy.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/Ps2RuntimeMaterial.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/Ps2RuntimeModel.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuOpaqueBatchBuilder.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuOpaqueUntexturedSetupBuilder.cpp \
	$(SOURCE_DIR)/platform/ps2/rendering/vu/Ps2VuPackedModel.cpp \
	$(HOST_DEBUGGER_DIR)/HostFile.cpp \
	$(HOST_DEBUGGER_DIR)/HostFileStream.cpp
HOST_DEBUGGER_OBJECTS := \
	$(patsubst $(HOST_DEBUGGER_DIR)/%.cpp,$(HOST_DEBUGGER_BUILD_DIR)/%.o,$(filter $(HOST_DEBUGGER_DIR)/%.cpp,$(HOST_DEBUGGER_SOURCES))) \
	$(patsubst $(SOURCE_DIR)/%.cpp,$(HOST_DEBUGGER_BUILD_DIR)/ps2-runtime/%.o,$(filter $(SOURCE_DIR)/%.cpp,$(HOST_DEBUGGER_SOURCES))) \
	$(HOST_DEBUGGER_BUILD_DIR)/generated/helengine_core_amalgamated.o \
	$(HOST_DEBUGGER_BUILD_DIR)/generated/runtime/runtime_scene_catalog_manifest.o \
	$(HOST_DEBUGGER_BUILD_DIR)/generated/runtime/runtime_ps2_asset_path_manifest.o

.PHONY: all clean ps2-host-debugger ps2-rendering-tests ps2-video-mode-tests ps2-textured-quad-tests

all: $(TARGET)

.PHONY: FORCE_NATIVE_CONFIG
FORCE_NATIVE_CONFIG:

$(NATIVE_CONFIG_STAMP): FORCE_NATIVE_CONFIG
	@mkdir -p $(dir $@)
	@printf '%s\n' '$(NATIVE_CONFIG_FINGERPRINT)' > $@.tmp
	@if ! cmp -s $@.tmp $@; then mv $@.tmp $@; else rm $@.tmp; fi

$(OBJECTS): Makefile $(NATIVE_CONFIG_STAMP)

-include $(OBJECTS:.o=.d)

ps2-rendering-tests: $(PS2_RENDERING_TEST_TARGET)
	$(PS2_RENDERING_TEST_TARGET)

$(PS2_RENDERING_TEST_TARGET): $(PS2_RENDERING_TEST_SOURCES)
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_CXXFLAGS) -I$(SOURCE_DIR) $^ -o $@

ps2-video-mode-tests: $(PS2_VIDEO_MODE_TEST_TARGET)
	$(PS2_VIDEO_MODE_TEST_TARGET)

$(PS2_VIDEO_MODE_TEST_TARGET): $(PS2_VIDEO_MODE_TEST_SOURCES)
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_CXXFLAGS) -I$(SOURCE_DIR) $^ -o $@

ps2-textured-quad-tests: $(PS2_TEXTURED_QUAD_GEOMETRY_TEST_TARGET) $(PS2_TEXTURED_QUAD_PRIMITIVE_TEST_TARGET)
	$(PS2_TEXTURED_QUAD_GEOMETRY_TEST_TARGET)
	$(PS2_TEXTURED_QUAD_PRIMITIVE_TEST_TARGET)

$(PS2_TEXTURED_QUAD_GEOMETRY_TEST_TARGET): tests/native/Ps2TexturedQuadGeometryTests.cpp $(SOURCE_DIR)/platform/ps2/rendering/Ps2TexturedQuadGeometry.hpp
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_CXXFLAGS) -I$(SOURCE_DIR) $< -o $@

$(PS2_TEXTURED_QUAD_PRIMITIVE_TEST_TARGET): tests/native/Ps2TexturedQuadPrimitiveTests.cpp $(SOURCE_DIR)/platform/ps2/rendering/Ps2TexturedQuadPrimitive.hpp $(SOURCE_DIR)/platform/ps2/rendering/Ps2TexturedQuadGeometry.hpp
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_CXXFLAGS) -I$(SOURCE_DIR) $< -o $@

$(GENERATED_CORE_STAGE_STAMP): $(GENERATED_CORE_STAGE_INPUTS) $(SOURCE_DIR)/app_context_ps2.hpp
	@rm -rf $(GENERATED_CORE_STAGE_ROOT)
	@mkdir -p $(GENERATED_CORE_STAGE_ROOT)
	@cp -R $(HELENGINE_CORE_CPP_ROOT)/. $(GENERATED_CORE_STAGE_ROOT)/
	@cp $(SOURCE_DIR)/app_context_ps2.hpp $(GENERATED_CORE_STAGE_ROOT)/system/app_context.hpp
	@touch $@

$(TARGET): $(OBJECTS)
	@mkdir -p $(dir $@)
	$(CXX) $(LDFLAGS) -o $@ $^ $(LDLIBS)
	$(STRIP) --strip-all $@

$(BUILD_DIR)/%.o: $(SOURCE_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: $(SOURCE_DIR)/%.irx-em Makefile
	@mkdir -p $(dir $@)
	@irx_path=$$(head -1 $<); \
		irx_symbol=$$(sed -n '2p' $<); \
		echo ".section .rodata" > $@.s; \
		echo ".align 4" >> $@.s; \
		echo ".global $$irx_symbol" >> $@.s; \
		echo ".global size_$$irx_symbol" >> $@.s; \
		echo "$$irx_symbol:" >> $@.s; \
		echo ".incbin \"$$irx_path\"" >> $@.s; \
		echo "1:" >> $@.s; \
		echo ".align 2" >> $@.s; \
		echo "size_$$irx_symbol:" >> $@.s; \
		echo ".word 1b - $$irx_symbol" >> $@.s
	$(AS) $@.s -o $@

$(BUILD_DIR)/platform/ps2/rendering/vu/programs/%.o: $(SOURCE_DIR)/platform/ps2/rendering/vu/programs/%.vsm
	@mkdir -p $(dir $@)
	$(EE_DVP) $< -o $@

$(BUILD_DIR)/platform/ps2/Ps2BootHost.o: $(GENERATED_CORE_STAGE_STAMP)
$(BUILD_DIR)/platform/ps2/Ps2InputBackend.o: $(GENERATED_CORE_STAGE_STAMP)
$(BUILD_DIR)/platform/ps2/audio/%.o: $(GENERATED_CORE_STAGE_STAMP)
$(BUILD_DIR)/platform/ps2/rendering/%.o: $(GENERATED_CORE_STAGE_STAMP)

$(BUILD_DIR)/generated/helengine_core_amalgamated.o: $(GENERATED_CORE_STAGE_ROOT)/helengine_core_unity.cpp $(GENERATED_CORE_STAGE_STAMP)
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/generated/runtime/runtime_startup_manifest.o: $(GENERATED_CORE_STAGE_ROOT)/runtime/runtime_startup_manifest.cpp $(GENERATED_CORE_STAGE_STAMP)
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/generated/runtime/runtime_scene_catalog_manifest.o: $(GENERATED_CORE_STAGE_ROOT)/runtime/runtime_scene_catalog_manifest.cpp $(GENERATED_CORE_STAGE_STAMP)
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/generated/runtime/runtime_code_module_manifest.o: $(GENERATED_CORE_STAGE_ROOT)/runtime/runtime_code_module_manifest.cpp $(GENERATED_CORE_STAGE_STAMP)
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/generated/runtime/runtime_ps2_asset_path_manifest.o: $(GENERATED_CORE_STAGE_ROOT)/runtime/runtime_ps2_asset_path_manifest.cpp $(GENERATED_CORE_STAGE_STAMP)
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(HOST_DEBUGGER_TARGET): $(HOST_DEBUGGER_OBJECTS)
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_CXXFLAGS) -o $@ $^

$(HOST_GENERATED_CORE_STAGE_STAMP): $(shell find $(HELENGINE_CORE_CPP_ROOT) -type f | sort)
	@rm -rf $(HOST_GENERATED_CORE_STAGE_ROOT)
	@mkdir -p $(HOST_GENERATED_CORE_STAGE_ROOT)
	@cp -R $(HELENGINE_CORE_CPP_ROOT)/. $(HOST_GENERATED_CORE_STAGE_ROOT)/
	@grep -v 'system/io/file-stream.cpp' $(HOST_GENERATED_CORE_STAGE_ROOT)/helengine_core_unity.cpp | grep -v 'system/io/file.cpp' > $(HOST_GENERATED_CORE_STAGE_ROOT)/helengine_core_unity.cpp.tmp
	@mv $(HOST_GENERATED_CORE_STAGE_ROOT)/helengine_core_unity.cpp.tmp $(HOST_GENERATED_CORE_STAGE_ROOT)/helengine_core_unity.cpp
	@touch $@

$(HOST_DEBUGGER_BUILD_DIR)/%.o: $(HOST_DEBUGGER_DIR)/%.cpp $(HOST_GENERATED_CORE_STAGE_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_CPPFLAGS) $(HOST_CXXFLAGS) -c $< -o $@

$(HOST_DEBUGGER_BUILD_DIR)/ps2-runtime/%.o: $(SOURCE_DIR)/%.cpp $(HOST_GENERATED_CORE_STAGE_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_CPPFLAGS) $(HOST_CXXFLAGS) -c $< -o $@

$(HOST_DEBUGGER_BUILD_DIR)/generated/helengine_core_amalgamated.o: $(HOST_GENERATED_CORE_STAGE_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_CPPFLAGS) $(HOST_CXXFLAGS) -c $(HOST_GENERATED_CORE_STAGE_ROOT)/helengine_core_unity.cpp -o $@

$(HOST_DEBUGGER_BUILD_DIR)/generated/runtime/runtime_ps2_asset_path_manifest.o: $(HOST_GENERATED_CORE_STAGE_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_CPPFLAGS) $(HOST_CXXFLAGS) -c $(HOST_GENERATED_CORE_STAGE_ROOT)/runtime/runtime_ps2_asset_path_manifest.cpp -o $@

$(HOST_DEBUGGER_BUILD_DIR)/generated/runtime/runtime_scene_catalog_manifest.o: $(HOST_GENERATED_CORE_STAGE_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_CPPFLAGS) $(HOST_CXXFLAGS) -c $(HOST_GENERATED_CORE_STAGE_ROOT)/runtime/runtime_scene_catalog_manifest.cpp -o $@

ps2-host-debugger: $(HOST_DEBUGGER_TARGET)

clean:
	@rm -rf $(BUILD_DIR)
	@rm -rf $(HOST_DEBUGGER_BUILD_DIR) $(HOST_DEBUGGER_DIR)/bin

