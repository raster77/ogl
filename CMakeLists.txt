cmake_minimum_required(VERSION 3.16)

project(ogl LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)

add_subdirectory(libs/glfw-3.5.1)
add_subdirectory(libs/glad)
add_subdirectory(libs/stb)
add_subdirectory(engine)
add_subdirectory(examples/sandbox)
add_subdirectory(examples/particles)
add_subdirectory(examples/rendertexture)
add_subdirectory(examples/primitives)
add_subdirectory(examples/shapes)
add_subdirectory(examples/stresstest)
add_subdirectory(examples/galaxies)
