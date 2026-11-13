# stb_vorbis.c is upstream's own implementation file (unlike stb_image.h/stb_truetype.h, it
# needs no separate *Impl.c wrapper defining an *_IMPLEMENTATION macro), so it's built directly.
#
# Always static, even in a shared build: stb holds no process-wide state, and a shared libstb would
# put every stbi_/stbtt_/stb_vorbis_ symbol in the process's namespace, where it collides with a
# consumer's own stb (a different version or config). Hidden visibility keeps the copies linked
# into libengine.so/libengine-audio.so from being re-exported.
add_library(stb STATIC StbImageImpl.c StbTruetypeImpl.c stb_vorbis.c)
set_target_properties(stb PROPERTIES C_VISIBILITY_PRESET hidden)

target_include_directories(stb PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
