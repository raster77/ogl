#include "gl2d/BlurEffect.hpp"

#include "gl2d/BlendMode.hpp"
#include "gl2d/Color.hpp"
#include "gl2d/PostProcessContext.hpp"
#include "gl2d/RenderWindow.hpp"
#include "gl2d/Texture.hpp"

#include <iostream>

namespace gl2d {

/* 17 taps spaced u_Radius texels apart along u_Direction, weighted 1 / (1 + i^2 * 0.15) -- the same
 * kernel examples/postprocess/Main.cpp proved out by hand as NEON_BLUR_HORIZONTAL/VERTICAL before
 * this class existed, generalized three ways: u_Radius replaces the example's hardcoded x3.0,
 * u_Direction replaces its two near-identical copies of this shader, and the sum runs over vec4
 * rather than vec3 to preserve alpha, which a general-purpose blur (unlike the example's
 * always-opaque glow) cannot assume away. */
static const char* BLUR_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec2 u_TexelSize;
uniform vec2 u_Direction;
uniform float u_Radius;

/* WEIGHTS[k] = 1 / (1 + k * k * 0.15), and INV_TOTAL_WEIGHT = 1 / sum of WEIGHTS[abs(i)] over
 * i in [-8, 8]. Spelled out as constants rather than recomputed per fragment: a driver that
 * unrolls the loop folds the naive form away, but nothing requires it to, and one that doesn't
 * pays 17 divides plus a serial accumulation chain on every fragment of a full-screen pass.
 * Regenerate both together if the 0.15 falloff or the tap count ever changes. */
const float WEIGHTS[9] = float[9](1.0, 0.86956522, 0.625, 0.42553191, 0.29411765,
		0.21052632, 0.15625, 0.11976048, 0.09433962);
const float INV_TOTAL_WEIGHT = 0.15174086;

void main()
{
	vec2 tapOffset = u_TexelSize * u_Direction * u_Radius;

	vec4 sum = vec4(0.0);
	for (int i = -8; i <= 8; ++i) {
		sum += texture(u_Texture, v_TexCoord + tapOffset * float(i)) * WEIGHTS[abs(i)];
	}

	o_Color = sum * INV_TOTAL_WEIGHT * v_Color;
}
)";

BlurEffect::BlurEffect(float radius) :
		blurShader(std::make_shared<Shader>(RenderWindow::getDefaultVertexSource(), BLUR_FRAGMENT_SOURCE)),
		radius(radius), targetFailureReported(false) {
}

void BlurEffect::setRadius(float radius) {
	this->radius = radius;
}

float BlurEffect::getRadius() const {
	return radius;
}

bool BlurEffect::isValid() const {
	return blurShader && blurShader->isValid();
}

void BlurEffect::ensureIntermediateTarget(uint32_t width, uint32_t height, Texture2D::Format format) {
	if (intermediateTarget && intermediateTarget->getWidth() == width
			&& intermediateTarget->getHeight() == height
			&& intermediateTarget->getTexture()->getFormat() == format) {
		return;
	}

	intermediateTarget = std::make_unique<RenderTexture>(width, height, format, false);
}

void BlurEffect::run(RenderWindow& window, const std::shared_ptr<Texture2D>& source, RenderTexture& destination) {
	/* Every early return below still writes the destination, through blitPassthrough: a chain has
	 * already committed to this effect by the time apply() runs, and expects the destination written
	 * -- see PostProcessEffect. */
	if (!isValid() || !source || !source->isValid()) {
		blitPassthrough(window, source, destination);
		return;
	}

	ensureIntermediateTarget(destination.getWidth(), destination.getHeight(),
			destination.getTexture()->getFormat());
	if (!intermediateTarget->isValid()) {
		if (!targetFailureReported) {
			std::cerr << "[gl2d] BlurEffect: intermediate target allocation failed ("
					<< destination.getWidth() << "x" << destination.getHeight()
					<< "); the source is passed through unblurred" << std::endl;
			targetFailureReported = true;
		}

		blitPassthrough(window, source, destination);
		return;
	}

	Vec2 size(static_cast<float>(destination.getWidth()), static_cast<float>(destination.getHeight()));

	blurShader->setFloat("u_Radius", radius);

	/* Texel size is always 1 / (size of whatever this particular pass samples), matching the
	 * contract ShaderEffect documents for u_TexelSize -- the horizontal pass reads source, the
	 * vertical pass reads intermediateTarget, and the two happen to share destination's size in
	 * every case this engine builds today, but resolving each from its own input keeps this
	 * correct if that ever stops being true (e.g. a source of a different size than destination). */
	blurShader->setFloat2("u_TexelSize",
			Vec2(1.0f / static_cast<float>(source->getWidth()), 1.0f / static_cast<float>(source->getHeight())));
	blurShader->setFloat2("u_Direction", Vec2(1.0f, 0.0f));
	window.setRenderTarget(*intermediateTarget);
	window.drawPass(size, source, blurShader);

	/* Safe even when destination *is* source (BloomEffect blurs its bright-pass target in place):
	 * the horizontal pass above has already issued its draw -- drawPass is never deferred, even when
	 * run() is called from inside a Drawable's draw -- so nothing still needs to read source when this
	 * pass overwrites it, and no pass ever samples the target it draws into. */
	blurShader->setFloat2("u_TexelSize",
			Vec2(1.0f / static_cast<float>(intermediateTarget->getWidth()),
					1.0f / static_cast<float>(intermediateTarget->getHeight())));
	blurShader->setFloat2("u_Direction", Vec2(0.0f, 1.0f));
	window.setRenderTarget(destination);
	window.drawPass(size, intermediateTarget->getTexture(), blurShader);
}

void BlurEffect::apply(const PostProcessContext& context) {
	run(context.window, context.source, context.destination);
}

} /* namespace gl2d */
