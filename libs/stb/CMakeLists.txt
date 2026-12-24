# Always static, even in a shared build: stb holds no process-wide state, and a shared libstb would
# put every stbi_/stbtt_ symbol in the process's namespace, where it collides with a consumer's own
# stb (a different version or config). Hidden visibility keeps the copy linked into libengine.so from
# being re-exported.
add_library(stb STATIC StbImageImpl.c StbTruetypeImpl.c)
set_target_properties(stb PROPERTIES C_VISIBILITY_PRESET hidden)

target_include_directories(stb PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
