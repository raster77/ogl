add_library(engine-audio STATIC
    src/AudioEngine.cpp
    src/Music.cpp
    src/Sound.cpp
    src/SoundBuffer.cpp
    src/SoundSource.cpp
    src/StbVorbisDecodingBackend.cpp
)

target_include_directories(engine-audio PUBLIC include)

# src/ holds StbVorbisDecodingBackend.hpp, the one header that includes <miniaudio.h>: kept out of
# include/ so no consumer can reach it, and miniaudio/stb linked PRIVATE below so the compiler, not a
# convention, keeps <miniaudio.h> out of consumer translation units.
target_include_directories(engine-audio PRIVATE src)

# gl2d::Time (engine/include/gl2d/Time.hpp) is a header-only vocabulary type -- no symbols to link
# -- reused here for playback durations/offsets instead of a second, engine-audio-local Time class.
# This is a header path only, not target_link_libraries(engine-audio ... engine): the two remain
# independent sibling static libraries, so an app using only audio never links the renderer.
# Relative to this directory rather than CMAKE_SOURCE_DIR, which is the *parent* project's root when
# this repository is pulled in with add_subdirectory. The path does expose every engine header, not
# just Time.hpp: including one of the others from an audio-only target compiles and only fails at
# link time.
target_include_directories(engine-audio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../engine/include)

target_link_libraries(engine-audio PRIVATE miniaudio stb)

# No -Werror=switch/-Werror=reorder here (contrast engine/CMakeLists.txt): those exist there to
# guard one specific default-less switch (shaderDataTypeInfo) and one specific declaration-order-
# dependent initializer, neither of which has an equivalent in this module yet -- SoundSource's
# getStatus() derives its Status from if/else, not a switch. Add them if that ever changes.
if(MSVC)
    target_compile_options(engine-audio PRIVATE /W4)
else()
    target_compile_options(engine-audio PRIVATE -Wall -Wextra)
endif()
