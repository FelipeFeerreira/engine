# Build sem cmake (esta máquina não tem cmake nem ninja): g++ direto.
# Quando o cmake existir, o CMakeLists.txt faz o mesmo.
CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O2 -g -Wall -Wextra -Wpedantic
CPPFLAGS += -Isrc -Ithird_party/glm
LDFLAGS  +=

SDL3_CFLAGS := $(shell pkg-config --cflags sdl3 2>/dev/null)
ifneq ($(strip $(SDL3_CFLAGS)),)
CPPFLAGS += -DENGINE_HAVE_SDL3 $(SDL3_CFLAGS)
LDFLAGS  += $(shell pkg-config --libs sdl3 2>/dev/null)
endif

CORE_SRC := $(wildcard src/core/*.cpp) $(wildcard src/platform/*.cpp)
ENGINE_SRC := $(CORE_SRC) src/main.cpp
TEST_SRC := $(filter-out src/main.cpp,$(ENGINE_SRC)) tests/run_tests.cpp
ENGINE_OBJ := $(ENGINE_SRC:%.cpp=build/%.o)
TEST_OBJ := $(TEST_SRC:%.cpp=build/%.o)

.PHONY: all run test clean

all: build/engine build/engine_tests

build/engine: $(ENGINE_OBJ)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDFLAGS)

build/engine_tests: $(TEST_OBJ)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDFLAGS)

build/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) -c $< -o $@

run: build/engine
	@mkdir -p logs
	./build/engine $(FRAMES)

test: build/engine_tests
	./build/engine_tests

clean:
	rm -rf build logs
