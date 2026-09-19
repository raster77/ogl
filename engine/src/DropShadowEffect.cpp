#include "gl2d/DropShadowEffect.hpp"

#include "gl2d/BlendMode.hpp"
#include "gl2d/PostProcessContext.hpp"
#include "gl2d/RenderWindow.hpp"
#include "gl2d/Texture.hpp"

#include <iostream>

namespace gl2d {

/* Recolors the source's silhouette to u_ShadowColor (alpha scaled by the source's own alpha) and
 * shifts it by u_SampleOffset, ready to blur. u_SampleOffset is already in texcoord space: run()
 * derives it from the screen-space offset, since its Y sign depends on the source (see there). */
static const char* SILHOUETTE_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec2 u_SampleOffset;
uniform vec4 u_ShadowColor;

void main()
{
	float sourceAlpha = texture(u_Texture, v_TexCoord - u_SampleOffset).a;
	o_Color = vec4(u_ShadowColor.rgb, sourceAlpha * u_ShadowColor.a) * v_Color;
}
)";

/* Composites the blurred, offset shadow silhouette (u_Texture, this pass's own source -- the
 * blur's output) behind the untouched source (u_Source, bound manually to unit 1 -- see run()), a
 * standard straight-alpha "source over shadow": the shadow only shows through where the source
 * doesn't fully cover it, exactly like a CSS drop-shadow rendering behind its element. Division by
 * outAlpha un-premultiplies the result, since neither input is itself premultiplied (every texture
 * in this engine carries straight alpha, matching BlendMode::ALPHA -- see CLAUDE.md); the max(...,
 * 0.0001) only guards the fully-transparent case (both inputs' alpha is 0) from a 0/0.
 *
 * v_TexCoord is laid out for u_Texture, which is always shadowTarget -- a RenderTexture, so
 * drawQuad has flipped it (Texture2D::arePixelsFlipped). u_Source only lines up with it when
 * u_Source is flipped too, which every chain input is but a file-loaded texture handed to run() is
 * not: u_FlipSourceY mirrors the lookup for that case, or the source would be composited upside
 * down against its own shadow. */
static const char* COMPOSITE_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform sampler2D u_Source;
uniform bool u_FlipSourceY;

void main()
{
	vec2 sourceCoord = u_FlipSourceY ? vec2(v_TexCoord.x, 1.0 - v_TexCoord.y) : v_TexCoord;
	vec4 shadow = texture(u_Texture, v_TexCoord);
	vec4 source = texture(u_Source, sourceCoord);

	float outAlpha = source.a + shadow.a * (1.0 - source.a);
	vec3 outColor = (source.rgb * source.a + shadow.rgb * shadow.a * (1.0 - source.a))
			/ max(outAlpha, 0.0001);

	o_Color = vec4(outColor, outAlpha) * v_Color;
}
)";

DropShadowEffect::DropShadowEffect(Vec2 offset, float blurRadius, Color shadowColor) :
		silhouetteShader(
				std::make_shared<Shader>(RenderWindow::getDefaultVertexSource(), SILHOUETTE_FRAGMENT_SOURCE)),
		compositeShader(std::make_shared<Shader>(RenderWindow::getDefaultVertexSource(), COMPOSITE_FRAGMENT_SOURCE)),
		blur(blurRadius), offset(offset), shadowColor(shadowColor), targetFailureReported(false) {
}

void DropShadowEffect::setOffset(const Vec2& offset) {
	this->offset = offset;
}

const Vec2& DropShadowEffect::getOffset() const {
	return offset;
}

void DropShadowEffect::setBlurRadius(float radius) {
	blur.setRadius(radius);
}

float DropShadowEffect::getBlurRadius() const {
	return blur.getRadius();
}

void DropShadowEffect::setShadowColor(const Color& color) {
	shadowColor = color;
}

const Color& DropShadowEffect::getShadowColor() const {
	return shadowColor;
}

bool DropShadowEffect::isValid() const {
	return silhouetteShader && silhouetteShader->isValid() && compositeShader && compositeShader->isValid()
			&& blur.isValid();
}

void DropShadowEffect::ensureShadowTarget(uint32_t width, uint32_t height) {
	if (shadowTarget && shadowTarget->getWidth() == width && shadowTarget->getHeight() == height) {
		return;
	}

	shadowTarget = std::make_unique<RenderTexture>(width, height);
}

void DropShadowEffect::run(RenderWindow& window, const std::shared_ptr<Texture2D>& source, RenderTexture& destination) {
	/* Every early return below still writes the destination, through blitPassthrough: a chain has
	 * already committed to this effect by the time apply() runs, and expects the destination written
	 * -- see PostProcessEffect. */
	if (!isValid() || !source || !source->isValid()) {
		blitPassthrough(window, source, destination);
		return;
	}

	ensureShadowTarget(destination.getWidth(), destination.getHeight());
	if (!shadowTarget->isValid()) {
		if (!targetFailureReported) {
			std::cerr << "[gl2d] DropShadowEffect: shadow target allocation failed ("
					<< destination.getWidth() << "x" << destination.getHeight()
					<< "); the source is passed through shadowless" << std::endl;
			targetFailureReported = true;
		}

		blitPassthrough(window, source, destination);
		return;
	}

	Vec2 size(static_cast<float>(destination.getWidth()), static_cast<float>(destination.getHeight()));

	/* offset is screen-space (+x right, +y down -- see DropShadowEffect.hpp). Shifting the image down
	 * on screen by dy texels means sampling dy texels *above* each output pixel, i.e. subtracting the
	 * offset from v_TexCoord: as is for a file-loaded source, whose texcoord Y grows downward like
	 * the screen, but with Y negated for a RenderTexture, whose texcoord Y grows *upward* inside a
	 * pass (drawQuad flips it -- see ShaderEffect). The X axis carries no such flip. Getting this
	 * backwards does not fail to compile or obviously misrender -- it just puts the shadow above the
	 * source instead of below it the moment dy != 0, which is exactly the kind of silent bug
	 * CLAUDE.md warns a directional pass is prone to. */
	float offsetY = source->arePixelsFlipped() ? -offset.y : offset.y;
	silhouetteShader->setFloat2("u_SampleOffset",
			Vec2(offset.x / static_cast<float>(source->getWidth()), offsetY / static_cast<float>(source->getHeight())));
	silhouetteShader->setFloat4("u_ShadowColor", shadowColor.toVec4());
	window.setRenderTarget(*shadowTarget);
	window.drawQuad(Mat4::identity(), size, Color::WHITE, source, silhouetteShader, BlendMode::NONE);

	/* In place, source and destination both shadowTarget -- legal, and it saves a second full-size
	 * target: BlurEffect's horizontal pass has finished reading it before its vertical pass writes it
	 * back (see BlurEffect::run). */
	blur.run(window, shadowTarget->getTexture(), *shadowTarget);

	/* Switching to destination leaves the batch empty (the silhouette pass and the two blur passes
	 * above are direct drawQuad calls, never batched), which is what lets the source texture bound to
	 * unit 1 below survive to this pass's own draw call -- the same invariant ShaderEffect::setSceneInput
	 * relies on. */
	window.setRenderTarget(destination);
	source->bind(1);
	compositeShader->setInt("u_Source", 1);
	compositeShader->setInt("u_FlipSourceY",
			source->arePixelsFlipped() != shadowTarget->getTexture()->arePixelsFlipped() ? 1 : 0);
	window.drawQuad(Mat4::identity(), size, Color::WHITE, shadowTarget->getTexture(), compositeShader,
			BlendMode::NONE);
}

void DropShadowEffect::apply(const PostProcessContext& context) {
	run(context.window, context.source, context.destination);
}

} /* namespace gl2d */
