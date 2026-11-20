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
  target_link_libraries(engine PRIVATE SDL3::SDL3)
endif()
