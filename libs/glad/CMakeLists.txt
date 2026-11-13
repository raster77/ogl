add_library(glad ${GL2D_DEP_TYPE} src/gl.c)

target_include_directories(glad PUBLIC include)
target_link_libraries(glad PUBLIC ${CMAKE_DL_LIBS})

# Shared build: the GL entry points are global *data* (function pointers), which a DLL cannot hand
# out through WINDOWS_EXPORT_ALL_SYMBOLS alone -- consumers must see them declared dllimport, or
# MSVC fails to link every glad_gl* they reference. glad's own GLAD_API_CALL macros do exactly
# that (and mark them visible on ELF), switched on by these two definitions.
if(GL2D_DEP_TYPE STREQUAL "SHARED")
    target_compile_definitions(glad PUBLIC GLAD_API_CALL_EXPORT PRIVATE GLAD_API_CALL_EXPORT_BUILD)
endif()
