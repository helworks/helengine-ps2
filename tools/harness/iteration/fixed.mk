# The archive already supplies the PS2 AppContext in the isolated include tree.
# The cold worker skips the ordinary staging stamp with make -o.
HELENGINE_CORE_CPP_ROOT := generated
override GENERATED_CORE_STAGE_ROOT := generated
include Makefile

CPPFLAGS += -Imanaged
CXXFLAGS += -pipe -g0
OBJECTS := $(filter-out build/generated/helengine_core_amalgamated.o,$(OBJECTS)) build/generated/engine.o build/generated/managed.o
$(OBJECTS): CXXFLAGS += -include decimal.hpp

build/generated/managed.o: managed.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

build/generated/engine.o: engine.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

.PHONY: fixed
fixed: $(OBJECTS)
	@printf '%s\n' $(OBJECTS) > build/objects.txt
	@! grep -E 'generated/(HarnessSceneComponent|HarnessState)\.(cpp|hpp)' $(wildcard $(OBJECTS:.o=.d))
	@tar cf /slot/fixed.tar -T build/objects.txt build/objects.txt
