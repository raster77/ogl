add_library(engine ${GL2D_LIB_TYPE}
    src/AnimatedSprite.cpp
    src/BloomEffect.cpp
    src/BlurEffect.cpp
    src/Buffer.cpp
    src/Canvas.cpp
    src/CanvasGradient.cpp
    src/CanvasPattern.cpp
    src/CircleShape.cpp
    src/Clock.cpp
    src/ConvexShape.cpp
    src/Color.cpp
    src/DropShadowEffect.cpp
    src/Easing.cpp
    src/Font.cpp
    src/FontFile.cpp
    src/Gamepad.cpp
    src/GlowEffect.cpp
    src/GlyphShelfPacker.cpp
    src/ImageData.cpp
    src/ImGuiLayer.cpp
    src/Keyboard.cpp
    src/Light.cpp
    src/LightLayer.cpp
    src/LightingEffect.cpp
    src/Math.cpp
    src/Mouse.cpp
    src/NinePatchSprite.cpp
    src/Occluder.cpp
    src/Path2D.cpp
    src/PostProcessChain.cpp
    src/PostProcessEffect.cpp
    src/PreciseSleep.cpp
    src/PrimitiveArray.cpp
    src/RectangleShape.cpp
    src/RenderTexture.cpp
    src/RenderWindow.cpp
    src/SdfFont.cpp
    src/SdfText.cpp
    src/Shader.cpp
    src/ShaderEffect.cpp
    src/Sprite.cpp
    src/SpriteSheet.cpp
    src/Text.cpp
    src/Texture.cpp
    src/TextureAtlas.cpp
    src/Transform.cpp
    src/Transformable.cpp
    src/Utf8.cpp
    src/VertexArray.cpp
    src/View.cpp
)

target_include_directories(engine PUBLIC include)

# stb is PRIVATE: no public header includes it, and it stays a static, hidden copy inside engine
# (see libs/stb/CMakeLists.txt).
target_link_libraries(engine PUBLIC glfw glad imgui PRIVATE stb)

# Shared build: GL2D_API (gl2d/ApiExport.hpp) exports on Windows while compiling the library and
# imports in consumers; elsewhere everything is hidden unless marked GL2D_API.
if(GL2D_BUILD_SHARED)
    target_compile_definitions(engine PUBLIC GL2D_SHARED PRIVATE GL2D_ENGINE_BUILD)
    set_target_properties(engine PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
    # C4251 ("needs to have dll-interface") fires on every exported class holding a std:: member.
    # It is noise when the DLL and its consumers share one compiler and runtime, which a project
    # built in one CMake tree always does; PUBLIC because consumers including the headers see it too.
    if(MSVC)
        target_compile_options(engine PUBLIC /wd4251)
    endif()
endif()

# The engine documents two compiler warnings as safety nets, so the build has to arm them:
# -Wswitch guards the default-less switch in shaderDataTypeInfo, and -Wreorder guards the
# maxVertices/maxIndices initialisers, which read maxQuads and so depend on declaration order.
# Both come with -Wall (neither is on by default); both are promoted to errors here.
if(MSVC)
    target_compile_options(engine PRIVATE /W4)
else()
    target_compile_options(engine PRIVATE -Wall -Wextra -Werror=switch -Werror=reorder)
endif()
