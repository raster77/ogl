#include "gl2d/GlowEffect.hpp"

#include "gl2d/BlendMode.hpp"
#include "gl2d/PostProcessContext.hpp"
#include "gl2d/RenderWindow.hpp"
#include "gl2d/Texture.hpp"

#include <iostream>

namespace gl2d {

/* Recolors the source's silhouette to u_GlowColor, alpha scaled by the source's own alpha --
 * DropShadowEffect's SILHOUETTE_FRAGMENT_SOURCE with the offset dropped: a halo is centered on
 * its source rather than cast in a direction, so there is no screen-space/texcoord-space
 * convention to reconcile here. */
static const char* TINT_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec4 u_GlowColor;

void main()
{
	float sourceAlpha = texture(u_Texture, v_TexCoord).a;
	o_Color = vec4(u_GlowColor.rgb, sourceAlpha * u_GlowColor.a) * v_Color;
}
)";

/* Adds the blurred, tinted halo (u_Texture, this pass's own source -- the blur's output) back
 * onto the untouched source (u_Source, bound manually to unit 1 -- see run()): additive, not
 * "source over" the way DropShadowEffect's composite is, since a halo is meant to brighten
 * rather than sit hidden behind an opaque source. outAlpha grows past the source's own
 * silhouette wherever the halo bleeds beyond it (clamped to 1), which is what lets the halo
 * remain visible around a fully opaque source's edges once this result is itself alpha-blended
 * onto something else. Division by outAlpha un-premultiplies the result, the same reasoning as
 * DropShadowEffect's composite: every texture in this engine carries straight alpha (matching
 * BlendMode::ALPHA -- see CLAUDE.md), so a downstream alpha blend expects that, not a
 * premultiplied color; the max(..., 0.0001) only guards the fully-transparent case from a 0/0.
 *
 * v_TexCoord is laid out for u_Texture, which is always glowTarget -- a RenderTexture, so drawQuad
 * has flipped it (Texture2D::arePixelsFlipped). u_Source only lines up with it when u_Source is
 * flipped too, which every chain input is but a file-loaded texture handed to run() is not:
 * u_FlipSourceY mirrors the lookup for that case, or the source would be composited upside down
 * against its own halo. */
static const char* COMPOSITE_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform sampler2D u_Source;
uniform bool u_FlipSourceY;
uniform float u_Intensity;

void main()
{
	vec2 sourceCoord = u_FlipSourceY ? vec2(v_TexCoord.x, 1.0 - v_TexCoord.y) : v_TexCoord;
	vec4 glow = texture(u_Texture, v_TexCoord);
	vec4 source = texture(u_Source, sourceCoord);

	vec3 added = glow.rgb * glow.a * u_Intensity;
	float outAlpha = clamp(source.a + glow.a * u_Intensity, 0.0, 1.0);
	vec3 outColor = (source.rgb * source.a + added) / max(outAlpha, 0.0001);

	o_Color = vec4(outColor, outAlpha) * v_Color;
}
)";

GlowEffect::GlowEffect(float blurRadius, Color glowColor, float intensity) :
		tintShader(std::make_shared<Shader>(RenderWindow::getDefaultVertexSource(), TINT_FRAGMENT_SOURCE)),
		compositeShader(std::make_shared<Shader>(RenderWindow::getDefaultVertexSource(), COMPOSITE_FRAGMENT_SOURCE)),
		blur(blurRadius), glowColor(glowColor), intensity(intensity), targetFailureReported(false) {
}

void GlowEffect::setBlurRadius(float radius) {
	blur.setRadius(radius);
}

float GlowEffect::getBlurRadius() const {
	return blur.getRadius();
}

void GlowEffect::setGlowColor(const Color& color) {
	glowColor = color;
}

const Color& GlowEffect::getGlowColor() const {
	return glowColor;
}

void GlowEffect::setIntensity(float intensity) {
	this->intensity = intensity;
}

float GlowEffect::getIntensity() const {
	return intensity;
}

bool GlowEffect::isValid() const {
	return tintShader && tintShader->isValid() && compositeShader && compositeShader->isValid() && blur.isValid();
}

void GlowEffect::ensureGlowTarget(uint32_t width, uint32_t height) {
	if (glowTarget && glowTarget->getWidth() == width && glowTarget->getHeight() == height) {
		return;
	}

	glowTarget = std::make_unique<RenderTexture>(width, height);
}

void GlowEffect::run(RenderWindow& window, const std::shared_ptr<Texture2D>& source, RenderTexture& destination) {
	/* Every early return below still writes the destination, through blitPassthrough: a chain has
	 * already committed to this effect by the time apply() runs, and expects the destination written
	 * -- see PostProcessEffect. */
	if (!isValid() || !source || !source->isValid()) {
		blitPassthrough(window, source, destination);
		return;
	}

	ensureGlowTarget(destination.getWidth(), destination.getHeight());
	if (!glowTarget->isValid()) {
		if (!targetFailureReported) {
			std::cerr << "[gl2d] GlowEffect: glow target allocation failed (" << destination.getWidth() << "x"
					<< destination.getHeight() << "); the source is passed through glowless" << std::endl;
			targetFailureReported = true;
		}

		blitPassthrough(window, source, destination);
		return;
	}

	Vec2 size(static_cast<float>(destination.getWidth()), static_cast<float>(destination.getHeight()));

	tintShader->setFloat4("u_GlowColor", glowColor.toVec4());
	window.setRenderTarget(*glowTarget);
	window.drawQuad(Mat4::identity(), size, Color::WHITE, source, tintShader, BlendMode::NONE);

	/* In place, source and destination both glowTarget -- legal, and it saves a second full-size
	 * target: BlurEffect's horizontal pass has finished reading it before its vertical pass writes
	 * it back (see BlurEffect::run). */
	blur.run(window, glowTarget->getTexture(), *glowTarget);

	/* Switching to destination leaves the batch empty (the tint pass and the two blur passes above
	 * are direct drawQuad calls, never batched), which is what lets the source texture bound to
	 * unit 1 below survive to this pass's own draw call -- the same invariant ShaderEffect::setSceneInput
	 * relies on. */
	window.setRenderTarget(destination);
	source->bind(1);
	compositeShader->setInt("u_Source", 1);
	compositeShader->setInt("u_FlipSourceY",
			source->arePixelsFlipped() != glowTarget->getTexture()->arePixelsFlipped() ? 1 : 0);
	compositeShader->setFloat("u_Intensity", intensity);
	window.drawQuad(Mat4::identity(), size, Color::WHITE, glowTarget->getTexture(), compositeShader,
			BlendMode::NONE);
}

void GlowEffect::apply(const PostProcessContext& context) {
	run(context.window, context.source, context.destination);
}

} /* namespace gl2d */
