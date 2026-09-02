add_library(engine STATIC
    src/AnimatedSprite.cpp
    src/BloomEffect.cpp
    src/BlurEffect.cpp
    src/Buffer.cpp
    src/Canvas.cpp
    src/CanvasGradient.cpp
    src/CircleShape.cpp
    src/Clock.cpp
    src/ConvexShape.cpp
    src/Color.cpp
    src/Easing.cpp
    src/Font.cpp
    src/Keyboard.cpp
    src/Math.cpp
    src/Mouse.cpp
    src/PostProcessChain.cpp
    src/PostProcessEffect.cpp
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
    src/Transform.cpp
    src/Transformable.cpp
    src/Utf8.cpp
    src/VertexArray.cpp
    src/View.cpp
)

target_include_directories(engine PUBLIC include)

target_link_libraries(engine PUBLIC glfw glad stb)

# The engine documents two compiler warnings as safety nets, so the build has to arm them:
# -Wswitch guards the default-less switch in shaderDataTypeInfo, and -Wreorder guards the
# maxVertices/maxIndices initialisers, which read maxQuads and so depend on declaration order.
# Both come with -Wall (neither is on by default); both are promoted to errors here.
if(MSVC)
    target_compile_options(engine PRIVATE /W4)
else()
    target_compile_options(engine PRIVATE -Wall -Wextra -Werror=switch -Werror=reorder)
endif()
