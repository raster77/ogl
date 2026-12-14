# Project target laid alongside the vendored sources, on the model of libs/stb/CMakeLists.txt:
# nothing in this folder is modified, only this file and Gl2dImConfig.hpp belong to us.
add_library(imgui ${GL2D_DEP_TYPE}
    imgui.cpp
    imgui_draw.cpp
    imgui_tables.cpp
    imgui_widgets.cpp
    imgui_demo.cpp
    misc/cpp/imgui_stdlib.cpp
    backends/imgui_impl_glfw.cpp
    backends/imgui_impl_opengl3.cpp
)

target_include_directories(imgui PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/backends
    ${CMAKE_CURRENT_SOURCE_DIR}/misc/cpp
)

# PUBLIC: imconfig.h warns that a configuration option must be seen *identically* by imgui*.cpp
# and by any user code that includes imgui.h, on pain of diverging memory layouts. GL2D_IMGUI_GL_LOADER
# stays PRIVATE: IMGUI_IMPL_OPENGL_LOADER_CUSTOM is only read by imgui_impl_opengl3.cpp and changes
# no struct layout, so glad doesn't need to be pulled into every translation unit that includes imgui.h.
target_compile_definitions(imgui
    PUBLIC IMGUI_USER_CONFIG="Gl2dImConfig.hpp"
    PRIVATE GL2D_IMGUI_GL_LOADER
)

target_link_libraries(imgui PUBLIC glfw glad)

# Shared build: ImGui's own IMGUI_API macro (see Gl2dImConfig.hpp) exports from imgui.dll and
# imports into whoever includes imgui.h.
if(GL2D_BUILD_SHARED)
    target_compile_definitions(imgui PUBLIC GL2D_IMGUI_SHARED PRIVATE GL2D_IMGUI_BUILD)
endif()
