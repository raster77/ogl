#include "gl2d/RenderTexture.hpp"

#include "gl2d/RenderWindow.hpp"

#include <glad/gl.h>

#include <iostream>

namespace gl2d {

RenderTexture::RenderTexture(uint32_t width, uint32_t height, Texture2D::Format format,
		bool withStencil) :
		owner(RenderWindow::getContextWindow()), rendererId(0), depthStencilRenderbuffer(0),
		width(width), height(height) {
	texture = std::make_shared<Texture2D>(width, height, format);
	if (!texture->isValid()) {
		std::cerr << "[gl2d] render texture failed: underlying texture allocation failed" << std::endl;
		return;
	}

	/* This render texture's default view Y-flips its projection (see the field below), so texel row
	 * 0 ends up at the *bottom* of whatever gets rendered into it -- the opposite of a Texture2D
	 * loaded from a file. RenderWindow::drawQuad reads this to keep Sprite consistent either way. */
	texture->setPixelsFlipped(true);

	/* Restored below rather than hard-bound back to 0: a RenderTexture can be constructed mid-frame,
	 * while some other target (the window, or another RenderTexture -- see PostProcessChain::addEffect)
	 * is the one actually bound. Rebinding 0 unconditionally would silently redirect whatever draws
	 * next into the window instead of that target. */
	int previousFramebuffer = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFramebuffer);

	glGenFramebuffers(1, &rendererId);
	glBindFramebuffer(GL_FRAMEBUFFER, rendererId);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
			texture->getRendererId(), 0);

	/* Combined depth/stencil renderbuffer: only the stencil half is ever used (see the class
	 * documentation), but GL_DEPTH24_STENCIL8 is the broadly-supported combined format, where a
	 * stencil-only GL_STENCIL_INDEX8 renderbuffer's support is less consistent across GL 3.3 core
	 * drivers. Depth stays untouched because GL_DEPTH_TEST is never enabled anywhere in this engine. */
	if (withStencil) {
		glGenRenderbuffers(1, &depthStencilRenderbuffer);
		glBindRenderbuffer(GL_RENDERBUFFER, depthStencilRenderbuffer);
		glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, static_cast<int>(width),
				static_cast<int>(height));
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER,
				depthStencilRenderbuffer);
		glBindRenderbuffer(GL_RENDERBUFFER, 0);
	}

	GLenum drawBuffer = GL_COLOR_ATTACHMENT0;
	glDrawBuffers(1, &drawBuffer);

	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		std::cerr << "[gl2d] render texture framebuffer incomplete" << std::endl;
		glBindFramebuffer(GL_FRAMEBUFFER, static_cast<uint32_t>(previousFramebuffer));
		glDeleteRenderbuffers(1, &depthStencilRenderbuffer);
		depthStencilRenderbuffer = 0;
		glDeleteFramebuffers(1, &rendererId);
		rendererId = 0;
		texture.reset();
		return;
	}

	/* A fresh renderbuffer's contents are undefined, and Canvas's single-coverage strokes assume every
	 * pixel of an unclipped target holds stencil 0 -- so zero it here rather than trust a clear()
	 * having run first. The scissor and the stencil write mask are the caller's: lifted for the clear,
	 * then put back. */
	if (withStencil) {
		GLboolean scissorWasEnabled = glIsEnabled(GL_SCISSOR_TEST);
		GLint previousStencilMask = 0xFF;
		glGetIntegerv(GL_STENCIL_WRITEMASK, &previousStencilMask);

		glDisable(GL_SCISSOR_TEST);
		glStencilMask(0xFF);
		glClearStencil(0);
		glClear(GL_STENCIL_BUFFER_BIT);
		glStencilMask(static_cast<GLuint>(previousStencilMask));
		if (scissorWasEnabled) {
			glEnable(GL_SCISSOR_TEST);
		}
	}

	glBindFramebuffer(GL_FRAMEBUFFER, static_cast<uint32_t>(previousFramebuffer));

	Vec2 size(static_cast<float>(width), static_cast<float>(height));
	defaultView = View(size * 0.5f, size);
	view = defaultView;
}

RenderTexture::~RenderTexture() {
	/* A window destroyed before this target took its context -- and every GL object in it -- along. */
	RenderWindow* window = RenderWindow::findLiveWindow(owner);
	if (!window) {
		return;
	}

	/* Makes the window's context current and moves it off this target if it is the active one. Must run
	 * before the deletes below, which would otherwise leave activeRenderView pointing at `view`. */
	RenderWindow* previousContextWindow = RenderWindow::getContextWindow();
	window->releaseRenderTarget(*this);

	glDeleteRenderbuffers(1, &depthStencilRenderbuffer);
	glDeleteFramebuffers(1, &rendererId);

	/* The caller may be mid-frame on another window, whose next batched draw assumes its own context
	 * is still the current one. */
	if (previousContextWindow && previousContextWindow != window) {
		previousContextWindow->makeContextCurrent();
	}
}

bool RenderTexture::isValid() const {
	return rendererId != 0;
}

uint32_t RenderTexture::getWidth() const {
	return width;
}

uint32_t RenderTexture::getHeight() const {
	return height;
}

const std::shared_ptr<Texture2D>& RenderTexture::getTexture() const {
	return texture;
}

uint32_t RenderTexture::getRendererId() const {
	return rendererId;
}

const View& RenderTexture::getView() const {
	return view;
}

const View& RenderTexture::getDefaultView() const {
	return defaultView;
}

} /* namespace gl2d */
