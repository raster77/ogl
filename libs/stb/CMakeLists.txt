# stb_vorbis.c is upstream's own implementation file (unlike stb_image.h/stb_truetype.h, it
# needs no separate *Impl.c wrapper defining an *_IMPLEMENTATION macro), so it's built directly.
add_library(stb STATIC StbImageImpl.c StbTruetypeImpl.c stb_vorbis.c)

target_include_directories(stb PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
