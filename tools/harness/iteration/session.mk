include fixed.mk
game_flags := $(filter-out -O2 -MMD -MP,$(CXXFLAGS)) -O0
prefix := $(CURDIR)/prefix.hpp
link_flags := $(LDFLAGS)
ifeq ($(INCREMENTAL),1)
link_flags += -flto-incremental=/slot/ram/tmp/inc
endif
ifeq ($(FULL),1)
link_flags += -Wl,-Map,build/helengine_ps2.map
endif
helpers :=
ifeq ($(RAPID),1)
helpers += build/templates.o
explicit := -fno-implicit-templates -fno-implicit-inline-templates
endif
ifneq ($(WRAP),)
helpers += build/probe.o
link_flags += -Wl,--wrap=$(WRAP)
endif
stamp = @awk '{print $$1}' /proc/uptime >> phases

.PHONY: warm edit
warm: $(helpers) $(prefix).gch

build/templates.o: templates.cpp
	$(CXX) $(CPPFLAGS) $(game_flags) -c $< -o $@

build/probe.o: probe.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(prefix).gch: $(prefix)
	$(CXX) $(CPPFLAGS) $(game_flags) $(explicit) -MMD -MF prefix.d -x c++-header -c $< -o $@
	! grep -E 'generated/(HarnessSceneComponent|HarnessState)\.(cpp|hpp)' prefix.d

edit:
	@: > phases
	$(stamp)
	$(CXX) $(CPPFLAGS) $(game_flags) $(explicit) -include $(prefix) -Werror=invalid-pch -H -c gameplay.cpp -o build/gameplay.o
	$(stamp)
	$(CXX) $(OBJECTS) $(helpers) build/gameplay.o $(link_flags) $(LDLIBS) -o $(TARGET)
	$(stamp)
