# Project target laid alongside the vendored sources, on the model of libs/stb/CMakeLists.txt:
# nothing in this folder is modified, miniaudio.c is upstream's own one-line implementation
# translation unit (the same #define-then-include shape as StbImageImpl.c), only this
# CMakeLists.txt belongs to us.
add_library(miniaudio STATIC miniaudio.c)

# Hidden, so a shared libengine-audio.so does not re-export every ma_* symbol: an application
# linking its own miniaudio would otherwise interpose on (or be interposed by) this copy.
set_target_properties(miniaudio PROPERTIES C_VISIBILITY_PRESET hidden)

target_include_directories(miniaudio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# miniaudio loads every platform audio backend (ALSA/PulseAudio/WASAPI/...) at runtime via
# dlopen/LoadLibrary, so no audio libraries are linked here. On Linux it still needs the
# runtime loader itself, pthread and libm; Windows needs neither (see the Compiling section
# of miniaudio.h).
if(UNIX AND NOT APPLE)
    find_package(Threads REQUIRED)
    target_link_libraries(miniaudio PUBLIC Threads::Threads dl m)
endif()
