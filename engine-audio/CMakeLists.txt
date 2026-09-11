add_library(engine-audio STATIC
    src/AudioEngine.cpp
    src/Music.cpp
    src/Sound.cpp
    src/SoundBuffer.cpp
    src/SoundSource.cpp
    src/StbVorbisDecodingBackend.cpp
)

target_include_directories(engine-audio PUBLIC include)

# gl2d::Time (engine/include/gl2d/Time.hpp) is a header-only vocabulary type -- no symbols to link
# -- reused here for playback durations/offsets instead of a second, engine-audio-local Time class.
# This is a header path only, not target_link_libraries(engine-audio ... engine): the two remain
# independent sibling static libraries, so an app using only audio never links the renderer.
target_include_directories(engine-audio PUBLIC ${CMAKE_SOURCE_DIR}/engine/include)

target_link_libraries(engine-audio PUBLIC miniaudio stb)

# No -Werror=switch/-Werror=reorder here (contrast engine/CMakeLists.txt): those exist there to
# guard one specific default-less switch (shaderDataTypeInfo) and one specific declaration-order-
# dependent initializer, neither of which has an equivalent in this module yet -- SoundSource's
# getStatus() derives its Status from if/else, not a switch. Add them if that ever changes.
if(MSVC)
    target_compile_options(engine-audio PRIVATE /W4)
else()
    target_compile_options(engine-audio PRIVATE -Wall -Wextra)
endif()
