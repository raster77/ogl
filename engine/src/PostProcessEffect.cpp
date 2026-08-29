#include "gl2d/PostProcessEffect.hpp"

#include "gl2d/BlendMode.hpp"
#include "gl2d/Color.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/RenderTexture.hpp"
#include "gl2d/RenderWindow.hpp"

namespace gl2d {

void PostProcessEffect::blitPassthrough(RenderWindow& window, const std::shared_ptr<Texture2D>& source,
		RenderTexture& destination) {
	if (!destination.isValid()) {
		return;
	}

	/* setRenderTarget rather than clear: BlendMode::NONE overwrites every texel of the destination
	 * anyway, and switching target without an intervening glClear is the same thing every other pass
	 * does (see ShaderEffect::apply). */
	window.setRenderTarget(destination);

	Vec2 size(static_cast<float>(destination.getWidth()), static_cast<float>(destination.getHeight()));
	window.drawQuad(Mat4::identity(), size, Color::WHITE, source, nullptr, BlendMode::NONE);
}

} /* namespace gl2d */
