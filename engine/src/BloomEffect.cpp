#include "gl2d/BloomEffect.hpp"

#include "gl2d/BlendMode.hpp"
#include "gl2d/Color.hpp"
#include "gl2d/PostProcessContext.hpp"
#include "gl2d/RenderWindow.hpp"
#include "gl2d/Texture.hpp"

#include <algorithm>
#include <iostream>

namespace gl2d {

/* Keeps only the already-bright/saturated pixels, so the dark background doesn't wash out
 * gray once blurred -- the LDR (RGBA8) threshold-on-brightness approach post-processing.md
 * documents as the trade-off against a true HDR bloom. Matches
 * examples/postprocess/Main.cpp's NEON_BRIGHT_PASS_FRAGMENT_SOURCE, with the threshold now a
 * uniform instead of hardcoded. */
static const char* BRIGHT_PASS_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform float u_Threshold;

void main()
{
	vec4 color = texture(u_Texture, v_TexCoord) * v_Color;
	float brightness = max(max(color.r, color.g), color.b);
	float mask = smoothstep(u_Threshold, u_Threshold + 0.4, brightness);
	o_Color = vec4(color.rgb * mask, 1.0);
}
)";

/* Additively composites the blurred glow (u_Texture, this pass's own source -- the blur's
 * output) back onto the untouched scene (u_Scene, bound manually to unit 1 -- see run()).
 * BlendMode::NONE still applies to the pass itself; the addition happens by hand in the
 * shader. Matches examples/postprocess/Main.cpp's NEON_COMPOSITE_FRAGMENT_SOURCE, with the
 * intensity now a uniform instead of hardcoded.
 *
 * u_SceneWeight exists because there is no "no scene" sampler to bind: run() may legitimately
 * be called without one, and a sampler left unset reads texture unit 0 -- which is this pass's
 * own glow, so the scene term would silently add the glow to itself a second time instead of
 * dropping out. Weighting it to 0 (and pointing u_Scene at unit 0, so it can never keep the
 * unit an earlier call gave it and sample a stale texture) makes the absence explicit. The
 * alpha follows the same switch: the scene's where there is a scene, opaque where there isn't.
 *
 * v_TexCoord is laid out for u_Texture, which is always glowTarget -- a RenderTexture, so drawQuad
 * has flipped it (Texture2D::arePixelsFlipped). u_Scene only lines up with it when the scene is
 * flipped too, which a chain's scene always is but a file-loaded texture handed to run() is not:
 * u_FlipSceneY mirrors the lookup for that case, or the scene would be composited upside down
 * against its own glow. */
static const char* COMPOSITE_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform sampler2D u_Scene;
uniform bool u_FlipSceneY;
uniform float u_Intensity;
uniform float u_SceneWeight;

void main()
{
	vec2 sceneCoord = u_FlipSceneY ? vec2(v_TexCoord.x, 1.0 - v_TexCoord.y) : v_TexCoord;
	vec4 scene = texture(u_Scene, sceneCoord);
	vec3 glow = texture(u_Texture, v_TexCoord).rgb;

	vec3 color = scene.rgb * u_SceneWeight + glow * u_Intensity;
	float alpha = mix(1.0, scene.a, u_SceneWeight);

	o_Color = vec4(color, alpha) * v_Color;
}
)";

BloomEffect::BloomEffect(float threshold, float intensity) :
		brightPassShader(std::make_shared<Shader>(RenderWindow::getDefaultVertexSource(),
				BRIGHT_PASS_FRAGMENT_SOURCE)),
		compositeShader(std::make_shared<Shader>(RenderWindow::getDefaultVertexSource(),
				COMPOSITE_FRAGMENT_SOURCE)),
		threshold(threshold), intensity(intensity), blurRadius(3.0f), downscale(2), compositeOnScene(false), targetFailureReported(false) {
}

void BloomEffect::setCompositeOnScene(bool compositeOnScene) {
	this->compositeOnScene = compositeOnScene;
}

bool BloomEffect::isCompositeOnScene() const {
	return compositeOnScene;
}

void BloomEffect::setThreshold(float threshold) {
	this->threshold = threshold;
}

float BloomEffect::getThreshold() const {
	return threshold;
}

void BloomEffect::setIntensity(float intensity) {
	this->intensity = intensity;
}

float BloomEffect::getIntensity() const {
	return intensity;
}

void BloomEffect::setBlurRadius(float radius) {
	blurRadius = radius;
}

float BloomEffect::getBlurRadius() const {
	return blurRadius;
}

void BloomEffect::setDownscale(uint32_t downscale) {
	this->downscale = std::max(1u, downscale);
}

uint32_t BloomEffect::getDownscale() const {
	return downscale;
}

bool BloomEffect::isValid() const {
	return brightPassShader && brightPassShader->isValid() && compositeShader && compositeShader->isValid()
			&& blur.isValid();
}

void BloomEffect::ensureGlowTarget(uint32_t width, uint32_t height) {
	if (glowTarget && glowTarget->getWidth() == width && glowTarget->getHeight() == height) {
		return;
	}

	glowTarget = std::make_unique<RenderTexture>(width, height, Texture2D::Format::RGBA, false);
}

void BloomEffect::run(RenderWindow& window, const std::shared_ptr<Texture2D>& source,
		const std::shared_ptr<Texture2D>& scene, RenderTexture& destination) {
	/* Every early return below still writes the destination, through blitPassthrough: a chain has
	 * already committed to this effect by the time apply() runs, and expects the destination written
	 * -- see PostProcessEffect. */
	if (!isValid() || !source || !source->isValid()) {
		blitPassthrough(window, source, destination);
		return;
	}

	/* Never below 1x1: a destination smaller than the downscale factor would otherwise ask for a
	 * zero-sized RenderTexture. */
	uint32_t glowWidth = std::max(1u, destination.getWidth() / downscale);
	uint32_t glowHeight = std::max(1u, destination.getHeight() / downscale);

	ensureGlowTarget(glowWidth, glowHeight);
	if (!glowTarget->isValid()) {
		if (!targetFailureReported) {
			std::cerr << "[gl2d] BloomEffect: glow target allocation failed (" << glowWidth << "x"
					<< glowHeight << "); the source is passed through unbloomed" << std::endl;
			targetFailureReported = true;
		}

		blitPassthrough(window, source, destination);
		return;
	}

	Vec2 glowSize(static_cast<float>(glowWidth), static_cast<float>(glowHeight));
	Vec2 size(static_cast<float>(destination.getWidth()), static_cast<float>(destination.getHeight()));

	/* Bright-pass straight into the downscaled target: the quad covers glowTarget's own default
	 * view, and the minification is the texture unit's GL_LINEAR filtering doing a box-ish
	 * downsample for free. Good enough here because everything it produces is about to be blurred --
	 * but only an exact box up to downscale 2: past it, the 2x2 bilinear footprint skips texels, and a
	 * highlight narrower than the gap can flicker in and out under motion (documented on
	 * setDownscale rather than clamped, since it is a quality/cost trade-off, not a bug). */
	brightPassShader->setFloat("u_Threshold", threshold);
	window.setRenderTarget(*glowTarget);
	window.drawPass(glowSize, source, brightPassShader);

	/* In place, source and destination both glowTarget -- legal, and it saves a second full glow
	 * target: BlurEffect's horizontal pass has finished reading it before its vertical pass writes
	 * it back (see BlurEffect::run). The radius is divided by the downscale so a caller's
	 * setBlurRadius stays measured in destination texels whatever the downscale is.
	 *
	 * Illegal to spell as blur.apply(...): PostProcessEffect::apply is protected with only
	 * PostProcessChain as a friend, and this class is not a BlurEffect -- see the class docs
	 * on both BlurEffect and BloomEffect for why run() exists instead. */
	blur.setRadius(blurRadius / static_cast<float>(downscale));
	blur.run(window, glowTarget->getTexture(), *glowTarget);

	/* Switching to destination leaves the batch empty (the bright-pass and the two blur passes above
	 * are drawPass calls, never batched), which is what lets the scene texture bound to unit 1
	 * below survive to this pass's own draw call -- the same invariant ShaderEffect::setSceneInput
	 * relies on. */
	window.setRenderTarget(destination);
	if (scene) {
		scene->bind(1);
		compositeShader->setInt("u_Scene", 1);
		compositeShader->setInt("u_FlipSceneY",
				scene->arePixelsFlipped() != glowTarget->getTexture()->arePixelsFlipped() ? 1 : 0);
		compositeShader->setFloat("u_SceneWeight", 1.0f);
	} else {
		/* Unit 0 rather than left alone: a sampler keeps whatever unit an earlier run gave it, and
		 * unit 0 is the one unit this pass always knows -- the drawPass below binds the glow there.
		 * u_SceneWeight is what actually drops the term; this just keeps the sampler off a stale
		 * unit, the same defense ShaderEffect::apply applies to an input that went invalid. */
		compositeShader->setInt("u_Scene", 0);
		compositeShader->setInt("u_FlipSceneY", 0);
		compositeShader->setFloat("u_SceneWeight", 0.0f);
	}

	compositeShader->setFloat("u_Intensity", intensity);
	/* The glow is upscaled back to destination size here, again by the texture unit's GL_LINEAR
	 * filtering -- a blurred image is exactly the kind of content that survives that. */
	window.drawPass(size, glowTarget->getTexture(), compositeShader);
}

void BloomEffect::apply(const PostProcessContext& context) {
	/* The previous effect's output by default, so effects placed before the bloom are not dropped
	 * from the base image; the raw scene only on request. */
	run(context.window, context.source, compositeOnScene ? context.scene : context.source,
			context.destination);
}

} /* namespace gl2d */
