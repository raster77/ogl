#include "TrailBuffer.hpp"

#include "gl2d/BlendMode.hpp"
#include "gl2d/Color.hpp"
#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderTexture.hpp"
#include "gl2d/RenderWindow.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace boids {

namespace {

/**
 * @brief The fade pass.
 *
 * Multiplying alone cannot empty an 8-bit target: a channel sitting at 1 multiplied by anything
 * above 0.5 rounds straight back to 1, so the faintest tail of every trail would stay lit for the
 * rest of the run. Subtracting a floor as well guarantees the decay actually lands on zero, while
 * the multiplication is what gives the fade its exponential shape.
 *
 * Note `v_TexCoord` is used as handed over: the pass is symmetric, so the upward-growing Y that
 * `RenderTexture` sampling implies changes nothing here.
 */
const char* FADE_FRAGMENT_SOURCE = R"(#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform float u_Fade;
uniform float u_Floor;

void main()
{
	vec4 source = texture(u_Texture, v_TexCoord);
	o_Color = vec4(max(source.rgb * u_Fade - vec3(u_Floor), vec3(0.0)), source.a * u_Fade);
}
)";

} /* namespace */

TrailBuffer::TrailBuffer(uint32_t width, uint32_t height) : width(0), height(0) {
	fadeShader = std::make_shared<gl2d::Shader>(gl2d::RenderWindow::getDefaultVertexSource(),
			FADE_FRAGMENT_SOURCE);
	if (!fadeShader->isValid()) {
		std::cerr << "TrailBuffer: fade shader failed to build; trails disabled" << std::endl;
	}

	resize(width, height);
}

TrailBuffer::~TrailBuffer() = default;

bool TrailBuffer::isValid() const {
	return fadeShader && fadeShader->isValid() && accumulation && accumulation->isValid()
			&& previous && previous->isValid();
}

void TrailBuffer::resize(uint32_t newWidth, uint32_t newHeight) {
	if (newWidth == 0 || newHeight == 0 || (newWidth == width && newHeight == height)) {
		return;
	}

	width = newWidth;
	height = newHeight;

	/* Reallocated rather than resized: a RenderTexture owns its framebuffer and attachment for
	 * life. Whatever the old pair held is dropped, which is the honest outcome anyway -- the
	 * accumulation is in pixels, and there is no meaningful way to carry pixels across a resize. */
	accumulation = std::make_unique<gl2d::RenderTexture>(width, height);
	previous = std::make_unique<gl2d::RenderTexture>(width, height);
	hasPreviousView = false;

	if (!accumulation->isValid() || !previous->isValid()) {
		std::cerr << "TrailBuffer: could not allocate a " << width << "x" << height
				<< " target; trails disabled" << std::endl;
	}
}

void TrailBuffer::setFadeSeconds(float seconds) {
	fadeSeconds = std::max(seconds, 0.01f);
}

float TrailBuffer::getFadeSeconds() const {
	return fadeSeconds;
}

void TrailBuffer::clear(gl2d::RenderWindow& window) {
	if (!isValid()) {
		return;
	}

	/* Transparent, not black: the composite is additive, so an empty trail must add nothing. */
	window.clear(*accumulation, gl2d::Color(0, 0, 0, 0));
	window.clear(*previous, gl2d::Color(0, 0, 0, 0));
	hasPreviousView = false;

	/* Clearing a RenderTexture makes it the active target; leaving it that way would silently
	 * redirect whatever the caller draws next into a trail buffer. */
	window.setRenderTarget();
}

void TrailBuffer::beginScene(gl2d::RenderWindow& window, const gl2d::View& worldView, float dt) {
	if (!isValid()) {
		return;
	}

	/* Cleared, then covered by the re-projected copy: with a camera in motion the previous image
	 * no longer spans the whole target, and whatever it does not cover has to end up empty rather
	 * than holding a frame from two moves ago. */
	window.clear(*accumulation, gl2d::Color(0, 0, 0, 0));
	window.setView(*accumulation, worldView);

	if (hasPreviousView) {
		/* Exponential decay written as a time constant, so the trail keeps its length whatever the
		 * frame rate; the floor is scaled the same way, one 8-bit level per sixtieth of a second,
		 * so the shape of the fade does not change with it either. */
		fadeShader->bind();
		fadeShader->setFloat("u_Fade", std::exp(-dt / fadeSeconds));
		fadeShader->setFloat("u_Floor", (1.0f / 255.0f) * std::min(dt * 60.0f, 4.0f));

		/* Place the previous image over exactly the rectangle of world it was rendered for: its
		 * own view's centre, size and rotation, expressed as a quad drawn under the current view.
		 * With a still camera this lands pixel for pixel back where it came from. */
		quad.setTexture(previous->getTexture());
		quad.setOrigin(gl2d::Vec2(static_cast<float>(width) * 0.5f,
				static_cast<float>(height) * 0.5f));
		quad.setScale(gl2d::Vec2(previousView.getSize().x / static_cast<float>(width),
				previousView.getSize().y / static_cast<float>(height)));
		quad.setRotation(previousView.getRotation());
		quad.setPosition(previousView.getCenter());

		/* NONE, not ALPHA: this pass *is* the target's new contents, faded -- it replaces them
		 * rather than blending with the clear it just followed. */
		window.draw(quad, gl2d::RenderStates(fadeShader, gl2d::BlendMode::NONE));
	}

	previousView = worldView;
	hasPreviousView = true;
}

void TrailBuffer::endScene(gl2d::RenderWindow& window) {
	if (!isValid()) {
		return;
	}

	window.setRenderTarget();
}

void TrailBuffer::composite(gl2d::RenderWindow& window) {
	if (!isValid()) {
		return;
	}

	/* Screen space, one texel per pixel: the accumulation is already in the window's resolution.
	 * The view is set here rather than assumed, since the caller may well have been drawing world
	 * geometry into the window just before this. */
	window.setView(window.getDefaultView());

	quad.setTexture(accumulation->getTexture());
	quad.setOrigin(gl2d::Vec2(0.0f, 0.0f));
	quad.setScale(gl2d::Vec2(1.0f, 1.0f));
	quad.setRotation(0.0f);
	quad.setPosition(gl2d::Vec2(0.0f, 0.0f));

	/* Additive: the trails are light on a dark ground, so the empty parts of the buffer add
	 * nothing and no alpha mask is needed. It also means a boid crossing its own old path reads
	 * brighter, which is what the eye expects of something glowing. */
	window.draw(quad, gl2d::RenderStates(gl2d::BlendMode::ADD));

	/* The frame just composited becomes the one the next beginScene fades. */
	accumulation.swap(previous);
}

} /* namespace boids */
