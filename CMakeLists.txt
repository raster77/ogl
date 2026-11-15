cmake_minimum_required(VERSION 3.16)

project(ogl LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

# Build engine/engine-audio as shared libraries (libengine.so / engine.dll) instead of static ones.
# The vendored deps follow (see GL2D_DEP_TYPE below); miniaudio stays static inside engine-audio, hence PIC.
option(GL2D_BUILD_SHARED "Build engine and engine-audio as shared libraries" OFF)
if(GL2D_BUILD_SHARED)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    set(GL2D_LIB_TYPE SHARED)
    # glfw, glad and imgui become real shared libraries too: glad's function pointers and imgui's
    # global context must exist once per process, shared by engine and by its consumers. glad's
    # data symbols are exported through its own GLAD_API_CALL_EXPORT macros, imgui through
    # IMGUI_API (Gl2dImConfig.hpp); engine and engine-audio use GL2D_API/GL2D_AUDIO_API.
    # stb and miniaudio stay static (with hidden visibility) inside the libraries that use them:
    # neither has process-wide state, and exporting them would clash with a consumer's own copy.
    set(GL2D_DEP_TYPE SHARED)
    # Windows resolves a DLL next to the executable: put everything in one directory.
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
else()
    set(GL2D_LIB_TYPE STATIC)
    set(GL2D_DEP_TYPE STATIC)
endif()

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)

# GLFW exports itself (GLFW_API). GLFW_LIBRARY_TYPE is its own override of BUILD_SHARED_LIBS, so
# the global variable (possibly a parent project's) is left untouched.
set(GLFW_LIBRARY_TYPE ${GL2D_DEP_TYPE} CACHE STRING "" FORCE)
add_subdirectory(libs/glfw-3.5.1)
add_subdirectory(libs/glad)
add_subdirectory(libs/stb)
add_subdirectory(libs/imgui-1.93.0)
add_subdirectory(libs/miniaudio-0.11.26)
add_subdirectory(engine)
add_subdirectory(engine-audio)
add_subdirectory(examples/sandbox)
add_subdirectory(examples/particles)
add_subdirectory(examples/rendertexture)
add_subdirectory(examples/postprocess)
add_subdirectory(examples/dropshadow)
add_subdirectory(examples/sdftext)
add_subdirectory(examples/primitives)
add_subdirectory(examples/shapes)
add_subdirectory(examples/spritesheet)
add_subdirectory(examples/stresstest)
add_subdirectory(examples/galaxies)
add_subdirectory(examples/droneswarm)
add_subdirectory(examples/boids)
add_subdirectory(examples/tweens)
add_subdirectory(examples/canvas)
add_subdirectory(examples/canvasshapes)
add_subdirectory(examples/canvasfillrules)
add_subdirectory(examples/canvasshadowclip)
add_subdirectory(examples/canvasui)
add_subdirectory(examples/geomap)
add_subdirectory(examples/walkers)
add_subdirectory(examples/ninepatch)
add_subdirectory(examples/canvaspixels)
add_subdirectory(examples/glow)
add_subdirectory(examples/imgui)
add_subdirectory(examples/imguiglow)
add_subdirectory(examples/beziereditor)
add_subdirectory(examples/gamepad)
add_subdirectory(examples/audio)
add_subdirectory(examples/audiospatialization)
add_subdirectory(examples/nestedtransforms)
add_subdirectory(examples/starwarscrawl)
add_subdirectory(examples/gamestates)
add_subdirectory(examples/planet)
add_subdirectory(examples/textureatlas)
add_subdirectory(examples/lighting)
