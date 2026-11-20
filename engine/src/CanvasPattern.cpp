#include "gl2d/CanvasPattern.hpp"

#include "gl2d/RenderWindow.hpp"

namespace gl2d {

/* Tiles and clips in the shader instead of through the texture's wrap mode, which is shared state
 * of a texture other draws (a Sprite, another pattern) may use too. v_TexCoord is in tile units:
 * a repeating axis wraps through fract(), a non-repeating one is transparent outside [0, 1), as the
 * real Canvas API's "no-repeat"/"repeat-x"/"repeat-y" are. textureGrad takes the derivatives of the
 * unwrapped coordinate, or the jump at each tile border would pick the lowest mip level there and
 * draw a line. The whole vec4 is masked (not only alpha): a premultiplied composite operation has
 * premultiplied the vertex color already, and u_PremultiplyTexels does the same to the texel. */
static const char* PATTERN_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec2 u_Repeat;
uniform float u_PremultiplyTexels;

void main()
{
	vec2 tile = v_TexCoord;
	bool outsideX = u_Repeat.x < 0.5 && (tile.x < 0.0 || tile.x >= 1.0);
	bool outsideY = u_Repeat.y < 0.5 && (tile.y < 0.0 || tile.y >= 1.0);
	if (outsideX || outsideY) {
		o_Color = vec4(0.0);
		return;
	}

	vec2 wrapped = mix(tile, fract(tile), u_Repeat);
	vec4 texel = textureGrad(u_Texture, wrapped, dFdx(tile), dFdy(tile));
	texel.rgb *= mix(1.0, texel.a, u_PremultiplyTexels);
	o_Color = texel * v_Color;
}
)";

CanvasPattern::CanvasPattern(const std::shared_ptr<Texture2D>& texture, PatternRepetition repetition) :
		texture(texture), repetition(repetition) {
	if (!texture || !texture->isValid()) {
		return;
	}

	shader = std::make_shared<Shader>(RenderWindow::getDefaultVertexSource(), PATTERN_FRAGMENT_SOURCE);
}

const std::shared_ptr<Texture2D>& CanvasPattern::getTexture() const {
	return texture;
}

PatternRepetition CanvasPattern::getRepetition() const {
	return repetition;
}

std::shared_ptr<Shader> CanvasPattern::getShader() const {
	if (!shader || !shader->isValid()) {
		return nullptr;
	}

	/* Deliberately no default label -- see Canvas.cpp's blendModeFor for the convention this
	 * follows, armed by -Werror=switch. */
	switch (repetition) {
	case PatternRepetition::Repeat:
		shader->setFloat2("u_Repeat", Vec2(1.0f, 1.0f));
		break;
	case PatternRepetition::RepeatX:
		shader->setFloat2("u_Repeat", Vec2(1.0f, 0.0f));
		break;
	case PatternRepetition::RepeatY:
		shader->setFloat2("u_Repeat", Vec2(0.0f, 1.0f));
		break;
	case PatternRepetition::NoRepeat:
		shader->setFloat2("u_Repeat", Vec2(0.0f, 0.0f));
		break;
	}

	return shader;
}

Vec2 CanvasPattern::texCoordAt(const Vec2& point) const {
	if (!texture || !texture->isValid()) {
		return Vec2();
	}

	float width = static_cast<float>(texture->getWidth());
	float height = static_cast<float>(texture->getHeight());
	return Vec2(width > 0.0f ? point.x / width : 0.0f, height > 0.0f ? point.y / height : 0.0f);
}

} /* namespace gl2d */
