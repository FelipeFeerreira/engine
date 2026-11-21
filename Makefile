# Build sem cmake (esta máquina não tem cmake nem ninja): g++ direto.
# Quando o cmake existir, o CMakeLists.txt faz o mesmo.
CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O2 -g -Wall -Wextra -Wpedantic
CPPFLAGS += -Isrc -Ithird_party -Ithird_party/glm -I$(IMGUI) -I$(IMGUI)/backends
LDFLAGS  +=

# Dependencias extraidas sem root em ~/opt/engine-deps (aprovado pelo Felipe em 21/11):
# libsdl3-dev, libsdl3-0 e libgl-dev. Nao altera o sistema.
DEPS ?= $(HOME)/opt/engine-deps
ifneq ($(wildcard $(DEPS)/usr/include/SDL3/SDL.h),)
CPPFLAGS += -I$(DEPS)/usr/include
LDFLAGS  += -L$(DEPS)/usr/lib/x86_64-linux-gnu -Wl,-rpath,$(DEPS)/usr/lib/x86_64-linux-gnu
SDL3_LOCAL := 1
endif

SDL3_CFLAGS := $(shell pkg-config --cflags sdl3 2>/dev/null)
ifeq ($(SDL3_LOCAL),1)
CPPFLAGS += -DENGINE_HAVE_SDL3
ifneq ($(wildcard $(DEPS)/usr/include/GL/glcorearb.h),)
CPPFLAGS += -DENGINE_HAVE_GL -DENGINE_HAVE_EDITOR -DENGINE_IMGUI_SYSTEM_GL
endif
LDFLAGS  += -lSDL3 -l:libGL.so.1  # libGL.so do pacote extraido aponta para o runtime do sistema
else ifneq ($(strip $(SDL3_CFLAGS)),)
CPPFLAGS += -DENGINE_HAVE_SDL3 $(SDL3_CFLAGS)
LDFLAGS  += $(shell pkg-config --libs sdl3 2>/dev/null) -l:libGL.so.1
endif

CORE_SRC := $(wildcard src/core/*.cpp) $(wildcard src/platform/*.cpp) $(wildcard src/render/*.cpp) $(wildcard src/game/*.cpp) $(wildcard src/scene/*.cpp) src/editor/editor.cpp src/editor/undo.cpp src/editor/probe.cpp
# Editor (M3a): ImGui vendorizado + backend SDL3/OpenGL3, so no binario com janela.
IMGUI ?= third_party/imgui
IMGUI_SRC := $(IMGUI)/imgui.cpp $(IMGUI)/imgui_draw.cpp $(IMGUI)/imgui_tables.cpp $(IMGUI)/imgui_widgets.cpp $(IMGUI)/backends/imgui_impl_sdl3.cpp $(IMGUI)/backends/imgui_impl_opengl3.cpp
EDITOR_SRC := src/editor/editor_app.cpp $(IMGUI_SRC)
ENGINE_SRC := $(CORE_SRC) $(EDITOR_SRC) src/main.cpp
TEST_SRC := $(CORE_SRC) tests/run_tests.cpp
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
