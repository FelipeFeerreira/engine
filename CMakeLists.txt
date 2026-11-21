# Caminho oficial quando cmake existir na máquina (hoje não existe: ver Makefile).
cmake_minimum_required(VERSION 3.24)
project(engine CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB_RECURSE CORE_SRC CONFIGURE_DEPENDS src/core/*.cpp src/platform/*.cpp)

add_executable(engine src/main.cpp ${CORE_SRC})
target_include_directories(engine PRIVATE src third_party/glm)

add_executable(engine_tests tests/run_tests.cpp ${CORE_SRC})
target_include_directories(engine_tests PRIVATE src third_party/glm)

enable_testing()
add_test(NAME core COMMAND engine_tests)

find_package(SDL3 QUIET)
if(SDL3_FOUND)
  target_compile_definitions(engine PRIVATE ENGINE_HAVE_SDL3)
  # o backend de janela chama glGetString/glReadPixels direto: precisa do libGL.
  # Nesta maquina so existe o runtime (libGL.so.1, do Mesa), sem o symlink de dev.
  find_package(OpenGL QUIET)
  if(OpenGL_FOUND AND OPENGL_gl_LIBRARY)
    target_link_libraries(engine PRIVATE SDL3::SDL3 OpenGL::GL)
  elseif(UNIX)
    target_link_libraries(engine PRIVATE SDL3::SDL3 "-l:libGL.so.1")
  else()
    target_link_libraries(engine PRIVATE SDL3::SDL3 opengl32)
  endif()
endif()
