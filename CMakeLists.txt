# Caminho oficial do M1 em diante: cmake (3.31.8 em ~/opt/engine-deps/cmake).
# O Makefile continua como alternativa sem cmake.
cmake_minimum_required(VERSION 3.24)
project(engine CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Núcleo + editor de estado (sem SDL/ImGui): é o que o binário de teste também compila.
file(GLOB_RECURSE CORE_SRC CONFIGURE_DEPENDS
     src/core/*.cpp src/platform/*.cpp src/render/*.cpp src/game/*.cpp src/scene/*.cpp
     src/editor/editor.cpp)

# ImGui (docking) vendorizado: só entra no binário com janela.
set(IMGUI_DIR third_party/imgui)
set(IMGUI_SRC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp)

add_executable(engine src/main.cpp ${CORE_SRC})
target_include_directories(engine PRIVATE src third_party third_party/glm)

add_executable(engine_tests tests/run_tests.cpp ${CORE_SRC})
target_include_directories(engine_tests PRIVATE src third_party third_party/glm)

enable_testing()
add_test(NAME core COMMAND engine_tests)

# Headers de GL 4.6: o alvo do M2 é glcorearb.h (perfil core, sem API legada).
find_path(ENGINE_GL_INCLUDE_DIR NAMES GL/glcorearb.h
          HINTS ${CMAKE_PREFIX_PATH}/include /usr/include)

find_package(SDL3 QUIET)
if(SDL3_FOUND)
  target_compile_definitions(engine PRIVATE ENGINE_HAVE_SDL3)
  target_link_libraries(engine PRIVATE SDL3::SDL3)
endif()

if(ENGINE_GL_INCLUDE_DIR AND SDL3_FOUND)
  # ENGINE_HAVE_GL só no binário com janela; engine_tests compila o stub do backend.
  target_compile_definitions(engine PRIVATE ENGINE_HAVE_GL)
  target_include_directories(engine PRIVATE ${ENGINE_GL_INCLUDE_DIR})
  # o backend chama gl* direto: precisa do libGL. Nesta máquina o symlink de dev vem do
  # pacote extraído em ~/opt/engine-deps (CMake o acha por CMAKE_PREFIX_PATH).
  find_package(OpenGL QUIET)
  if(OpenGL_FOUND AND OPENGL_gl_LIBRARY)
    target_link_libraries(engine PRIVATE OpenGL::GL)
  elseif(UNIX)
    target_link_libraries(engine PRIVATE "-l:libGL.so.1")
  else()
    target_link_libraries(engine PRIVATE opengl32)
  endif()

  # Editor (M3a): ImGui + backend SDL3/OpenGL3.
  target_sources(engine PRIVATE src/editor/editor_app.cpp ${IMGUI_SRC})
  target_compile_definitions(engine PRIVATE ENGINE_HAVE_EDITOR ENGINE_IMGUI_SYSTEM_GL)
  target_include_directories(engine PRIVATE ${IMGUI_DIR} ${IMGUI_DIR}/backends)
endif()
