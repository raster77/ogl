#include "gl2d/PostProcessChain.hpp"

#include "gl2d/BlendMode.hpp"
#include "gl2d/PostProcessContext.hpp"
#include "gl2d/RenderWindow.hpp"

namespace gl2d {

PostProcessChain::PostProcessChain(RenderWindow& window, uint32_t width, uint32_t height) :
		window(window), width(width), height(height) {
	sceneTarget = std::make_unique<RenderTexture>(width, height);
	result = sceneTarget->getTexture();
}

bool PostProcessChain::isValid() const {
	return sceneTarget->isValid();
}

void PostProcessChain::ensurePingPongTargets() {
	if (pingPongTargets[0]) {
		return;
	}

	pingPongTargets[0] = std::make_unique<RenderTexture>(width, height, Texture2D::Format::RGBA, false);
	pingPongTargets[1] = std::make_unique<RenderTexture>(width, height, Texture2D::Format::RGBA, false);
}

void PostProcessChain::addEffect(const std::shared_ptr<PostProcessEffect>& effect) {
	if (!effect) {
		return;
	}

	ensurePingPongTargets();
	effects.push_back(effect);
}

void PostProcessChain::clearEffects() {
	effects.clear();
}

void PostProcessChain::resize(uint32_t newWidth, uint32_t newHeight) {
	if (newWidth == width && newHeight == height) {
		return;
	}

	width = newWidth;
	height = newHeight;

	/* The camera lives in sceneTarget->view, which a fresh RenderTexture resets to its own default --
	 * carry a caller's setView() across the resize, the same convention RenderWindow follows for the
	 * window itself (only the *default* view tracks a resize; the active one is left alone so a
	 * caller's camera survives it). A caller who never called setView is left alone: they expect the
	 * scene to keep matching the new size, which is the whole point of resize(). */
	const View& previousView = sceneTarget->getView();
	const View& previousDefaultView = sceneTarget->getDefaultView();
	bool hadCustomView = previousView.getCenter().x != previousDefaultView.getCenter().x
			|| previousView.getCenter().y != previousDefaultView.getCenter().y
			|| previousView.getSize().x != previousDefaultView.getSize().x
			|| previousView.getSize().y != previousDefaultView.getSize().y
			|| previousView.getRotation() != previousDefaultView.getRotation()
			|| previousView.getViewportPosition().x != previousDefaultView.getViewportPosition().x
			|| previousView.getViewportPosition().y != previousDefaultView.getViewportPosition().y
			|| previousView.getViewportSize().x != previousDefaultView.getViewportSize().x
			|| previousView.getViewportSize().y != previousDefaultView.getViewportSize().y;
	View viewToRestore = previousView;

	/* Draining whatever is pending into the old target here, right before it is replaced, matters if
	 * resize() runs mid-frame (tests/PostProcessMidFrameMutation.cpp): deleting sceneTarget's
	 * framebuffer while it is the one GL has bound implicitly rebinds the window's default framebuffer
	 * underneath RenderWindow's own bookkeeping (activeRenderView is left pointing at the just-freed
	 * target). Left alone, the next flush point -- typically display()'s -- would silently push
	 * whatever was pending, meant for the old-sized target, into the window instead. A no-op the rest
	 * of the time (nothing pending, already the active target). */
	window.setRenderTarget(*sceneTarget);

	/* ...and then back to the window, *before* the old sceneTarget is freed on the next line: without
	 * it, RenderWindow::activeRenderView would point into a destroyed RenderTexture until the
	 * setRenderTarget below re-establishes the new one. ~RenderTexture now detaches itself from the
	 * window too; this stays so the old target is drained at a point chosen here. */
	window.setRenderTarget();

	sceneTarget = std::make_unique<RenderTexture>(width, height);
	result = sceneTarget->getTexture();

	if (hadCustomView) {
		setView(viewToRestore);
	}

	/* Re-establishes the new sceneTarget -- rather than whatever the deletion above implicitly left
	 * bound -- as RenderWindow's active render target, so a draw right after resize(), or display()'s
	 * own assert, see the target resize() actually produced. */
	window.setRenderTarget(*sceneTarget);

	/* Only recreated if they had already been allocated -- a chain with no effect yet must stay as
	 * cheap after a resize as it was before one. */
	if (pingPongTargets[0]) {
		pingPongTargets[0] = std::make_unique<RenderTexture>(width, height, Texture2D::Format::RGBA, false);
		pingPongTargets[1] = std::make_unique<RenderTexture>(width, height, Texture2D::Format::RGBA, false);
	}
}

void PostProcessChain::clear(const Color& color) {
	if (!isValid()) {
		return;
	}

	window.clear(*sceneTarget, color);
}

void PostProcessChain::display() {
	if (!isValid()) {
		return;
	}

	/* Pushes the scene's pending quads into sceneTarget. Asserts sceneTarget is the active target,
	 * i.e. that clear() was called this frame -- the same contract RenderWindow::display(target) has. */
	window.display(*sceneTarget);

	/* A scissor rectangle left on by the scene (a Canvas::clip() not yet restored, or a direct
	 * setScissor) would otherwise carry into every pass and the blit -- bindRenderTarget re-applies it
	 * on each switch -- and crop the whole processed image to it. Restored after the blit, like the
	 * view, for whatever is drawn on top. */
	std::optional<IntRect> callerScissor = window.getScissor();
	window.resetScissor();

	std::shared_ptr<Texture2D> source = sceneTarget->getTexture();
	uint32_t destinationIndex = 0;

	for (const std::shared_ptr<PostProcessEffect>& effect : effects) {
		if (!effect || !effect->isValid()) {
			continue;
		}

		/* A ping-pong target can fail to allocate (out of VRAM, a 0x0 chain size) without isValid()
		 * catching it -- that only checks sceneTarget. Skipping the effect here, leaving source
		 * unchanged, is what window.display(destination) below would otherwise assert on in debug (the
		 * target switch failing to move activeRenderView to a target that was never bound) or, in
		 * release, silently push the batch into whatever target was active before. The index is left
		 * alone: nothing was written, so `source` still sits in the other target, and flipping would
		 * make the next effect write into the very texture it reads. */
		if (!pingPongTargets[destinationIndex] || !pingPongTargets[destinationIndex]->isValid()) {
			continue;
		}

		RenderTexture& destination = *pingPongTargets[destinationIndex];
		PostProcessContext context{ window, source, sceneTarget->getTexture(), destination };
		effect->apply(context);

		/* An effect ends on its own immediate draw call (or several), so nothing is left batched --
		 * but flush anyway: an effect is user-extensible and may have used the batched path. */
		window.display(destination);

		source = destination.getTexture();
		destinationIndex = 1 - destinationIndex;
	}

	result = source;

	/* Blit into the window. setView before the target switch: bindRenderTarget resolves the viewport
	 * from the view it is handed. */
	View callerView = window.getView();
	window.setView(window.getDefaultView());
	window.setRenderTarget();

	Vec2 windowSize(static_cast<float>(window.getWidth()), static_cast<float>(window.getHeight()));
	window.drawQuad(Mat4::identity(), windowSize, Color::WHITE, source, nullptr, BlendMode::NONE);

	/* Flushes the blit under the default view (setView flushes *before* assigning), then hands the
	 * caller's camera back for whatever is drawn on top. */
	window.setView(callerView);

	if (callerScissor) {
		window.setScissor(*callerScissor);
	}
}

void PostProcessChain::setView(const View& view) {
	window.setView(*sceneTarget, view);
}

const View& PostProcessChain::getView() const {
	return sceneTarget->getView();
}

const View& PostProcessChain::getDefaultView() const {
	return sceneTarget->getDefaultView();
}

const std::shared_ptr<Texture2D>& PostProcessChain::getResult() const {
	return result;
}

uint32_t PostProcessChain::getWidth() const {
	return width;
}

uint32_t PostProcessChain::getHeight() const {
	return height;
}

} /* namespace gl2d */
