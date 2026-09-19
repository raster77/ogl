#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

/*
 * Night-time drone-show demo: every drone starts scattered across the full area of a square, holds
 * that formation briefly, then eases into an eye shape (an "eyelid" outline plus a filled iris)
 * over a fixed morph duration, and finally keeps the iris drones sweeping left and right forever,
 * as if the eye were looking around. The eye outline is a closed-form parametric curve (see
 * buildEyeOutline below), and the square/iris fills are uniform random disk/square sampling, so
 * every drone's target position is computed, never hand-placed.
 *
 * At 5000 drones the formation is drawn through a gl2d::PostProcessChain running a bloom pass
 * (bright-pass, separable blur, additive composite onto the untouched scene -- the same four-pass
 * technique examples/postprocess's neon glow uses) so the swarm reads as glowing points of light
 * rather than flat quads, and through a View zoomed out past the window's own pixel size so the
 * enlarged formation still fits with room around it.
 */

namespace {

constexpr float HOLD_SQUARE_DURATION = 1.4f;
constexpr float MORPH_DURATION = 8.2f;
constexpr float LOOK_PERIOD = 4.5f;

constexpr std::size_t OUTLINE_DRONE_COUNT = 3200; /* Even: split equally between the two eyelids. */
constexpr std::size_t IRIS_DRONE_COUNT = 1800;

/* The scene is drawn through a view this much larger than the window, in world units, so the
 * enlarged formation below (scaled up to keep the same drone density as a smaller swarm would
 * have) still fits with room to spare -- see main()'s View setup. */
constexpr float VIEW_ZOOM_OUT = 2.4f;

/**
 * @brief Eases `t` (expected in [0, 1]) with a cubic smoothstep, for a formation that accelerates
 * out of the square and decelerates into the eye rather than moving at a constant rate.
 */
float smoothstep01(float t) {
	float clamped = std::clamp(t, 0.0f, 1.0f);
	return clamped * clamped * (3.0f - 2.0f * clamped);
}

/**
 * @brief One drone in the swarm: a fixed launch position on the square, a fixed rest position on
 * the eye's outline (only meaningful for outline drones), a fixed offset from the iris center
 * (only meaningful for iris drones), and the color/current position it is drawn with.
 */
struct Drone {
	gl2d::Vec2 squarePosition;
	gl2d::Vec2 eyeRestPosition;
	gl2d::Vec2 irisOffset;
	gl2d::Vec2 position;
	bool isIris;
	gl2d::Color color;
};

enum class Phase { Square, Morphing, Watching };

/**
 * @brief Owns the whole swarm and animates it through three phases: holding a square, morphing
 * into an eye, then endlessly sweeping the iris left and right inside the settled eye outline.
 * Every drone's square and eye-rest positions are assigned once at construction; `update` only
 * ever changes each drone's current `position` toward whatever its phase says it should be.
 */
class EyeDroneShow {
public:
	/**
	 * @brief Builds the swarm and assigns every drone's square and eye-rest positions.
	 *
	 * @param center World position the square and eye are both centered on.
	 * @param squareHalfSide Half of the starting square's side length.
	 * @param eyeHalfWidth Half-width of the settled eye outline, corner to corner.
	 * @param eyeHalfHeight Half-height of the settled eye outline at its widest point.
	 * @param irisRadius Radius of the filled iris disk.
	 * @param random Shared random engine to draw from.
	 */
	EyeDroneShow(const gl2d::Vec2& center, float squareHalfSide, float eyeHalfWidth, float eyeHalfHeight,
			float irisRadius, std::mt19937& random) :
			center(center) {
		drones.resize(OUTLINE_DRONE_COUNT + IRIS_DRONE_COUNT);

		/* Both eyelids are arcs of a circle of radius `eyelidRadius`, offset vertically by
		 * `eyelidCenterOffset` -- see buildEyeOutline's Doxygen for the construction. Shared here so
		 * the iris sweep limit below (computeIrisMaxOffset) can reason about the same circles. */
		float eyelidCenterOffset =
				(eyeHalfWidth * eyeHalfWidth - eyeHalfHeight * eyeHalfHeight) / (2.0f * eyeHalfHeight);
		float eyelidRadius = eyelidCenterOffset + eyeHalfHeight;

		buildEyeOutline(eyelidCenterOffset, eyelidRadius);
		buildIris(irisRadius, random);
		assignSquareLaunchPositions(squareHalfSide, random);
		irisMaxOffset = computeIrisMaxOffset(eyelidCenterOffset, eyelidRadius, irisRadius);

		for (Drone& drone : drones) {
			drone.position = drone.squarePosition;
		}
	}

	/**
	 * @brief Advances the current phase and moves every drone toward what that phase demands.
	 *
	 * @param dt Elapsed time, in seconds, since the previous update.
	 */
	void update(float dt) {
		phaseElapsed += dt;

		switch (phase) {
		case Phase::Square:
			if (phaseElapsed >= HOLD_SQUARE_DURATION) {
				phase = Phase::Morphing;
				phaseElapsed = 0.0f;
			}
			break;

		case Phase::Morphing: {
			float eased = smoothstep01(phaseElapsed / MORPH_DURATION);
			for (Drone& drone : drones) {
				gl2d::Vec2 restTarget = drone.isIris ? (center + drone.irisOffset) : drone.eyeRestPosition;
				drone.position = drone.squarePosition + (restTarget - drone.squarePosition) * eased;
			}
			if (phaseElapsed >= MORPH_DURATION) {
				phase = Phase::Watching;
				phaseElapsed = 0.0f;
			}
			break;
		}

		case Phase::Watching: {
			float pupilOffsetX = irisMaxOffset * std::sin(phaseElapsed * (2.0f * gl2d::PI / LOOK_PERIOD));
			for (Drone& drone : drones) {
				drone.position =
						drone.isIris ? (center + gl2d::Vec2(pupilOffsetX, 0.0f) + drone.irisOffset) : drone.eyeRestPosition;
			}
			break;
		}
		}
	}

	/**
	 * @brief Draws every drone as a small quad.
	 *
	 * Drawn as `RectangleShape`es rather than `CircleShape`s so all 5000 go through the batched
	 * quad path (`RenderWindow::drawQuad`, up to `WindowProps::maxQuads` per draw call) instead of
	 * `CircleShape`'s unbatched immediate `glDrawArrays` per shape -- circles would mean 5000 draw
	 * calls a frame. The bloom pass in main() rounds off the visible edges anyway.
	 *
	 * Outline drones use additive blending: spread thinly along the eyelid arcs, they barely overlap,
	 * so summing brightness just gives the arc a soft glow instead of washing it out. Iris drones use
	 * ordinary alpha blending instead: packed edge-to-edge across a filled disk, additive would sum
	 * dozens of overlapping quads per pixel and clip straight to white, losing the iris color
	 * entirely -- alpha blending keeps the pupil a solid, readable color no matter how many drones
	 * cover the same pixel.
	 *
	 * @param window Render window to draw into.
	 */
	void draw(gl2d::RenderWindow& window) {
		for (const Drone& drone : drones) {
			float size = drone.isIris ? IRIS_DRONE_SIZE : OUTLINE_DRONE_SIZE;
			shape.setSize(gl2d::Vec2(size, size));
			shape.setOrigin(gl2d::Vec2(size / 2.0f, size / 2.0f));
			shape.setPosition(drone.position);
			shape.setColor(drone.color);
			window.draw(shape, drone.isIris ? gl2d::BlendMode::ALPHA : gl2d::BlendMode::ADD);
		}
	}

	/**
	 * @brief Gets a short label for the current phase, for on-screen status text.
	 *
	 * @return A label naming the current phase.
	 */
	const char* phaseName() const {
		switch (phase) {
		case Phase::Square:
			return "Formation : carre";
		case Phase::Morphing:
			return "Formation : transformation en oeil";
		default:
			return "Formation : oeil (pupille en mouvement)";
		}
	}

private:
	static constexpr float OUTLINE_DRONE_SIZE = 6.0f;
	static constexpr float IRIS_DRONE_SIZE = 9.0f;
	static constexpr float IRIS_SWEEP_MARGIN = 20.0f;

	/**
	 * @brief Fills the first `OUTLINE_DRONE_COUNT` drones' eye-rest positions with points evenly
	 * spaced along the eye's two eyelid arcs, and their colors with a cool white-blue.
	 *
	 * Each eyelid is the arc of a circle of radius `eyelidRadius` offset vertically by
	 * `eyelidCenterOffset` from center, sized so the two arcs meet at corners and reach the eye's
	 * half-height at their midpoint -- the classic vesica/lens construction, which is why it reads
	 * as an eye rather than an ellipse.
	 *
	 * @param eyelidCenterOffset Vertical offset of each eyelid circle's center from the eye's center.
	 * @param eyelidRadius Radius of each eyelid circle.
	 */
	void buildEyeOutline(float eyelidCenterOffset, float eyelidRadius) {
		float cornerAngle = std::asin(eyelidCenterOffset / eyelidRadius);

		std::size_t halfCount = OUTLINE_DRONE_COUNT / 2;
		for (std::size_t k = 0; k < halfCount; ++k) {
			float t = static_cast<float>(k) / static_cast<float>(halfCount - 1);
			float theta = cornerAngle + (gl2d::PI - 2.0f * cornerAngle) * t;
			float x = eyelidRadius * std::cos(theta);
			float y = eyelidRadius * std::sin(theta) - eyelidCenterOffset;

			Drone& upperDrone = drones[2 * k];
			upperDrone.eyeRestPosition = center + gl2d::Vec2(x, y);
			upperDrone.isIris = false;
			upperDrone.color = OUTLINE_COLOR;

			Drone& lowerDrone = drones[2 * k + 1];
			lowerDrone.eyeRestPosition = center + gl2d::Vec2(x, -y);
			lowerDrone.isIris = false;
			lowerDrone.color = OUTLINE_COLOR;
		}
	}

	/**
	 * @brief Computes how far the iris center can move from the eye's center, in either horizontal
	 * direction, while the whole iris disk stays clear of both eyelid arcs.
	 *
	 * Each eyelid is the boundary of a disk of radius `eyelidRadius` centered `eyelidCenterOffset`
	 * above/below the eye's center; the iris disk (radius `irisRadius`, center on the horizontal
	 * midline) stays entirely inside both exactly while its center's distance to each eyelid disk's
	 * center is at most `eyelidRadius - irisRadius` -- shrunk by `IRIS_SWEEP_MARGIN` for a visible
	 * gap rather than a graze. That distance shrinks as the iris center moves away from the middle
	 * (both vertically, which does not happen here, and horizontally, which does), so solving it for
	 * the horizontal offset at zero vertical offset gives the sweep limit that keeps the pupil out of
	 * the corners and off the eyelids at the full extent of its travel.
	 *
	 * @param eyelidCenterOffset Vertical offset of each eyelid circle's center from the eye's center.
	 * @param eyelidRadius Radius of each eyelid circle.
	 * @param irisRadius Radius of the iris disk.
	 * @return The largest safe horizontal offset, or 0 if the iris cannot fit with any margin.
	 */
	static float computeIrisMaxOffset(float eyelidCenterOffset, float eyelidRadius, float irisRadius) {
		float allowedCenterDistance = eyelidRadius - irisRadius - IRIS_SWEEP_MARGIN;
		float horizontalOffsetSquared =
				allowedCenterDistance * allowedCenterDistance - eyelidCenterOffset * eyelidCenterOffset;
		return std::sqrt(std::max(horizontalOffsetSquared, 0.0f));
	}

	/**
	 * @brief Fills the remaining `IRIS_DRONE_COUNT` drones' offsets with points sampled uniformly
	 * inside a disk (so the iris reads as a solid filled circle, not a ring), and their colors with
	 * a vivid blue.
	 *
	 * @param irisRadius Radius of the iris disk.
	 * @param random Shared random engine to draw from.
	 */
	void buildIris(float irisRadius, std::mt19937& random) {
		std::uniform_real_distribution<float> unitRange(0.0f, 1.0f);

		for (std::size_t i = OUTLINE_DRONE_COUNT; i < drones.size(); ++i) {
			float r = irisRadius * std::sqrt(unitRange(random));
			float angle = 2.0f * gl2d::PI * unitRange(random);

			Drone& drone = drones[i];
			drone.irisOffset = gl2d::Vec2(r * std::cos(angle), r * std::sin(angle));
			drone.isIris = true;
			drone.color = IRIS_COLOR;
		}
	}

	/**
	 * @brief Assigns every drone a launch position sampled uniformly across the whole square's
	 * area (not just its outline), independent of outline/iris identity, so the initial square is
	 * an evenly filled block of drones rather than a hollow frame.
	 *
	 * @param squareHalfSide Half of the square's side length.
	 * @param random Shared random engine to draw from.
	 */
	void assignSquareLaunchPositions(float squareHalfSide, std::mt19937& random) {
		std::uniform_real_distribution<float> coordinateRange(-squareHalfSide, squareHalfSide);

		for (Drone& drone : drones) {
			drone.squarePosition = center + gl2d::Vec2(coordinateRange(random), coordinateRange(random));
		}
	}

	static inline const gl2d::Color OUTLINE_COLOR = gl2d::Color(195, 225, 255);
	static inline const gl2d::Color IRIS_COLOR = gl2d::Color(70, 160, 255);

	gl2d::Vec2 center;
	float irisMaxOffset = 0.0f;
	std::vector<Drone> drones;
	gl2d::RectangleShape shape;
	Phase phase = Phase::Square;
	float phaseElapsed = 0.0f;
};

} /* namespace */

/*
 * Bloom, pass 1: bright-pass only, no blur yet -- keeps only the already-bright/saturated pixels
 * (the drones and their additive overlaps), so the dark night-sky background doesn't wash out gray
 * once blurred. Same LDR (RGBA8) threshold-on-luminance approach as examples/postprocess's neon glow.
 */
static const char* BLOOM_BRIGHT_PASS_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;

void main()
{
	vec4 color = texture(u_Texture, v_TexCoord) * v_Color;
	float brightness = max(max(color.r, color.g), color.b);
	float mask = smoothstep(0.3, 0.7, brightness);
	o_Color = vec4(color.rgb * mask, 1.0);
}
)";

/*
 * Bloom, passes 2 and 3: a separable blur -- one horizontal pass, one vertical -- so each drone's
 * bright-pass dot spreads into a soft glow wide enough to visibly bleed past its own small quad.
 */
static const char* BLOOM_BLUR_HORIZONTAL_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec2 u_TexelSize;

void main()
{
	vec3 sum = vec3(0.0);
	float totalWeight = 0.0;

	for (int i = -8; i <= 8; ++i) {
		float weight = 1.0 / (1.0 + float(i * i) * 0.15);
		vec2 offset = vec2(u_TexelSize.x * float(i) * 3.0, 0.0);
		sum += texture(u_Texture, v_TexCoord + offset).rgb * weight;
		totalWeight += weight;
	}

	o_Color = vec4(sum / totalWeight, 1.0) * v_Color;
}
)";

static const char* BLOOM_BLUR_VERTICAL_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec2 u_TexelSize;

void main()
{
	vec3 sum = vec3(0.0);
	float totalWeight = 0.0;

	for (int i = -8; i <= 8; ++i) {
		float weight = 1.0 / (1.0 + float(i * i) * 0.15);
		vec2 offset = vec2(0.0, u_TexelSize.y * float(i) * 3.0);
		sum += texture(u_Texture, v_TexCoord + offset).rgb * weight;
		totalWeight += weight;
	}

	o_Color = vec4(sum / totalWeight, 1.0) * v_Color;
}
)";

/*
 * Bloom, pass 4: additively composites the blurred glow (u_Texture, this pass's source -- the
 * vertical blur's output) back onto the untouched scene (u_Scene, bound via setSceneInput).
 */
static const char* BLOOM_COMPOSITE_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform sampler2D u_Scene;

void main()
{
	vec4 scene = texture(u_Scene, v_TexCoord);
	vec3 glow = texture(u_Texture, v_TexCoord).rgb;

	o_Color = vec4(scene.rgb + glow * 1.6, scene.a) * v_Color;
}
)";

int main() {
	gl2d::WindowProps windowProps("gl2d drone swarm", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	gl2d::PostProcessChain chain(window, static_cast<uint32_t>(window.getWidth()),
			static_cast<uint32_t>(window.getHeight()));

	auto bloomBrightPass = std::make_shared<gl2d::ShaderEffect>(BLOOM_BRIGHT_PASS_FRAGMENT_SOURCE);
	auto bloomBlurHorizontal = std::make_shared<gl2d::ShaderEffect>(BLOOM_BLUR_HORIZONTAL_FRAGMENT_SOURCE);
	auto bloomBlurVertical = std::make_shared<gl2d::ShaderEffect>(BLOOM_BLUR_VERTICAL_FRAGMENT_SOURCE);
	auto bloomComposite = std::make_shared<gl2d::ShaderEffect>(BLOOM_COMPOSITE_FRAGMENT_SOURCE);
	bloomComposite->setSceneInput("u_Scene");

	chain.addEffect(bloomBrightPass);
	chain.addEffect(bloomBlurHorizontal);
	chain.addEffect(bloomBlurVertical);
	chain.addEffect(bloomComposite);

	std::mt19937 random(std::random_device{}());

	gl2d::Vec2 windowSize(static_cast<float>(window.getWidth()), static_cast<float>(window.getHeight()));
	gl2d::Vec2 center = windowSize * 0.5f;

	/* Scaled up from a smaller swarm's proportions (roughly sqrt(5000 / 880) larger in every linear
	 * dimension) to keep the same drone density per unit area at 5000 drones instead of a few
	 * hundred -- see VIEW_ZOOM_OUT above for how this still fits in the window. */
	EyeDroneShow show(center, 550.0f, 620.0f, 310.0f, 130.0f, random);

	gl2d::View swarmView(center, windowSize * VIEW_ZOOM_OUT);
	chain.setView(swarmView);

	auto font = std::make_shared<gl2d::Font>("assets/Fluctuation.otf");

	gl2d::Text titleText(font, "Spectacle de drones nocturne", 32.0f);
	titleText.setColor(gl2d::Color(230, 230, 235));
	titleText.setPosition(gl2d::Vec2(30.0f, 20.0f));

	gl2d::Text phaseText(font, "", 22.0f);
	phaseText.setColor(gl2d::Color(205, 205, 215));
	phaseText.setPosition(gl2d::Vec2(30.0f, 64.0f));

	const float FPS_TEXT_MARGIN = 30.0f;
	gl2d::Text fpsText(font, "FPS: --", 22.0f);
	fpsText.setColor(gl2d::Color(205, 205, 215));
	fpsText.setPosition(
			gl2d::Vec2(windowSize.x - fpsText.getLocalBounds().width - FPS_TEXT_MARGIN, FPS_TEXT_MARGIN));

	gl2d::Clock frameClock;
	float fpsAccumulator = 0.0f;
	int fpsFrameCount = 0;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* resized = event->getIf<gl2d::Event::Resized>()) {
				/* A minimized window reports 0x0 (see RenderWindow's own framebufferSizeCallback):
				 * resizing the chain to that fails every target's allocation and logs "framebuffer
				 * incomplete" for nothing. Skip it and keep the chain at its last usable size. */
				if (resized->width > 0 && resized->height > 0) {
					chain.resize(static_cast<uint32_t>(resized->width), static_cast<uint32_t>(resized->height));
					windowSize = gl2d::Vec2(static_cast<float>(resized->width), static_cast<float>(resized->height));
					swarmView.setSize(windowSize * VIEW_ZOOM_OUT);
					chain.setView(swarmView);

					/* The window's own active view doesn't auto-follow a resize by design (see
					 * RenderWindow::setView) -- titleText/phaseText/fpsText are drawn straight onto
					 * the window, not through the chain, so without this they'd stay pinned to the
					 * pre-resize 1280x720 view and drift or disappear once fullscreen changes the
					 * framebuffer size, the same way the FPS text did in examples/sandbox. */
					window.setView(window.getDefaultView());
				}
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::F11) {
					window.toggleFullscreen();
				}
			}
		}

		float dt = frameClock.restart().asSeconds();

		/* Averaged over a short window rather than shown per-frame, since an instantaneous 1/dt
		 * jitters even when the frame rate itself is stable. */
		fpsAccumulator += dt;
		fpsFrameCount++;
		if (fpsAccumulator >= 0.5f) {
			int fps = static_cast<int>(std::round(static_cast<float>(fpsFrameCount) / fpsAccumulator));
			fpsText.setString("FPS: " + std::to_string(fps));
			fpsText.setPosition(
					gl2d::Vec2(windowSize.x - fpsText.getLocalBounds().width - FPS_TEXT_MARGIN, FPS_TEXT_MARGIN));

			fpsAccumulator = 0.0f;
			fpsFrameCount = 0;
		}

		show.update(dt);
		phaseText.setString(show.phaseName());

		chain.clear(gl2d::Color(6, 6, 14));
		show.draw(window);
		chain.display();

		window.draw(titleText);
		window.draw(phaseText);
		window.draw(fpsText);
		window.display();
	}

	return 0;
}
