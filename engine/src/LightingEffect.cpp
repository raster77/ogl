#include "gl2d/LightingEffect.hpp"

#include "gl2d/LightLayer.hpp"
#include "gl2d/PostProcessContext.hpp"
#include "gl2d/RenderTexture.hpp"
#include "gl2d/RenderWindow.hpp"
#include "gl2d/Texture.hpp"

#include <algorithm>

namespace gl2d {

/* u_Texture is the scene (this pass's source), u_LightMap the layer's floating-point light map on
 * unit 1. Both are RenderTextures in a chain, so v_TexCoord lines up for both; u_FlipLightY mirrors
 * the light map's lookup when the source is a file-loaded texture (not flipped) instead -- the same
 * reasoning as BloomEffect's u_FlipSceneY. The product is computed in float and only clamped when
 * written, which is what lets a light map value above 1 brighten the scene. */
static const char* LIGHTING_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform sampler2D u_LightMap;
uniform bool u_FlipLightY;
uniform float u_Exposure;

void main()
{
	vec2 lightCoord = u_FlipLightY ? vec2(v_TexCoord.x, 1.0 - v_TexCoord.y) : v_TexCoord;
	vec4 scene = texture(u_Texture, v_TexCoord);
	vec3 light = texture(u_LightMap, lightCoord).rgb * u_Exposure;

	o_Color = vec4(scene.rgb * light, scene.a) * v_Color;
}
)";

LightingEffect::LightingEffect(LightLayer& layer) :
		layer(layer),
		lightingShader(std::make_shared<Shader>(RenderWindow::getDefaultVertexSource(),
				LIGHTING_FRAGMENT_SOURCE)),
		exposure(1.0f) {
}

void LightingEffect::setView(const View& newView) {
	view = newView;
}

const std::optional<View>& LightingEffect::getView() const {
	return view;
}

void LightingEffect::setExposure(float newExposure) {
	exposure = std::max(0.0f, newExposure);
}

float LightingEffect::getExposure() const {
	return exposure;
}

bool LightingEffect::isValid() const {
	return lightingShader && lightingShader->isValid() && layer.isValid();
}

void LightingEffect::run(RenderWindow& window, const std::shared_ptr<Texture2D>& source,
		RenderTexture& destination) {
	/* Every early return still writes the destination -- see PostProcessEffect. */
	if (!isValid() || !source || !source->isValid()) {
		blitPassthrough(window, source, destination);
		return;
	}

	/* Fills the light map, then leaves the window's framebuffer active; the target switch just below
	 * therefore finds the batch empty, which is what keeps the light map bound to unit 1 alive until
	 * the drawPass -- the same invariant ShaderEffect::setSceneInput relies on. */
	layer.render(window, view ? *view : window.getDefaultView());

	std::shared_ptr<Texture2D> lightMap = layer.getLightMap();

	window.setRenderTarget(destination);
	lightMap->bind(1);
	lightingShader->setInt("u_LightMap", 1);
	lightingShader->setInt("u_FlipLightY", source->arePixelsFlipped() != lightMap->arePixelsFlipped() ? 1 : 0);
	lightingShader->setFloat("u_Exposure", exposure);

	Vec2 size(static_cast<float>(destination.getWidth()), static_cast<float>(destination.getHeight()));
	window.drawPass(size, source, lightingShader);
}

void LightingEffect::apply(const PostProcessContext& context) {
	run(context.window, context.source, context.destination);
}

} /* namespace gl2d */
