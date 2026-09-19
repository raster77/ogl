#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

/*
 * Simplified galaxy-formation demo: two protogalactic star clouds collapse from a diffuse,
 * inflated radius down to a characteristic shape and keep evolving after that -- an elliptical
 * galaxy (isotropic orbits, no net spin: dispersion-supported, like a real elliptical) and a
 * spiral galaxy (ordered, differential rotation winding arms, like a real disk galaxy's flat
 * rotation curve). Star distribution and kinematics are the one thing that differs between the
 * two, so that is the one seam factored out behind GalaxyMorphology: Galaxy itself only knows how
 * to ease a star's radius toward its target and integrate its angle, the same generic "collapse
 * and orbit" loop for either shape (Open/Closed -- a third morphology, e.g. a barred spiral,
 * plugs in without touching Galaxy or main()).
 */

namespace {

constexpr std::size_t STAR_COUNT = 40000;
constexpr float GALAXY_RADIUS = 200.0f;

/* Per second; how fast a star eases from its inflated starting radius toward its target orbit --
 * exponential decay toward a moving target, not a fixed-duration animation. */
constexpr float SETTLE_RATE = 0.6f;

/** One star's evolving orbital state and fixed color, generated once by a GalaxyMorphology. */
struct Star {
	float radius;
	float targetRadius;
	float angle;
	float angularVelocity;
	gl2d::Color color;
};

/**
 * Linear interpolation between two colors, channel by channel.
 */
gl2d::Color lerpColor(const gl2d::Color& from, const gl2d::Color& to, float t) {
	auto lerpChannel = [t](uint8_t a, uint8_t b) {
		return static_cast<uint8_t>(static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * t);
	};
	return gl2d::Color(lerpChannel(from.r, to.r), lerpChannel(from.g, to.g), lerpChannel(from.b, to.b));
}

/* A simplified blackbody-ish stellar color sequence, hot/blue to cool/red -- the same O-B-A-F-G-
 * K-M ordering real stars fall along, just collapsed to five stops. */
constexpr int STAR_PALETTE_SIZE = 5;
constexpr gl2d::Color STAR_PALETTE[STAR_PALETTE_SIZE] = {
	gl2d::Color(157, 180, 255), // hot blue-white (O/B) -- young, massive
	gl2d::Color(202, 216, 255), // blue-white (A)
	gl2d::Color(255, 244, 214), // yellow-white (G) -- sun-like
	gl2d::Color(255, 192, 130), // orange (K)
	gl2d::Color(255, 140, 110), // red-orange (M) -- old, cool
};

/**
 * Picks a star color along STAR_PALETTE, biased by `hotBias` (0 = fully old/cool population, 1 =
 * fully young/hot), with per-star temperature and brightness scatter so a single population still
 * reads as a field of individually-colored points rather than one flat tint.
 */
gl2d::Color pickStarColor(std::mt19937& random, float hotBias) {
	std::uniform_real_distribution<float> temperatureJitterRange(-0.22f, 0.22f);
	std::uniform_real_distribution<float> brightnessRange(0.78f, 1.18f);

	float temperature = std::clamp(hotBias + temperatureJitterRange(random), 0.0f, 1.0f);
	float paletteIndex = (1.0f - temperature) * static_cast<float>(STAR_PALETTE_SIZE - 1);
	int lowIndex = static_cast<int>(paletteIndex);
	int highIndex = std::min(lowIndex + 1, STAR_PALETTE_SIZE - 1);
	gl2d::Color blended = lerpColor(
			STAR_PALETTE[lowIndex], STAR_PALETTE[highIndex], paletteIndex - static_cast<float>(lowIndex));

	float brightness = brightnessRange(random);
	return gl2d::Color(static_cast<uint8_t>(std::clamp(static_cast<float>(blended.r) * brightness, 0.0f, 255.0f)),
			static_cast<uint8_t>(std::clamp(static_cast<float>(blended.g) * brightness, 0.0f, 255.0f)),
			static_cast<uint8_t>(std::clamp(static_cast<float>(blended.b) * brightness, 0.0f, 255.0f)));
}

/**
 * @brief Strategy that shapes one galaxy morphology: how its stars are distributed and how they
 * move. `Galaxy` depends on this abstraction rather than on `SpiralMorphology`/
 * `EllipticalMorphology` directly (Dependency Inversion), so it can host any morphology a caller
 * injects (Liskov Substitution) and gains new ones without being modified (Open/Closed) --
 * `Galaxy`'s only other job, easing a star's radius toward its target and drawing the result, is
 * common to every morphology and stays out of this interface (Interface Segregation).
 */
class GalaxyMorphology {
public:
	virtual ~GalaxyMorphology() = default;

	/**
	 * @brief Generates one star's settled orbital state and color for this morphology.
	 *
	 * @param random Shared random engine to draw from.
	 * @param galaxyRadius Radius, in pixels, the settled galaxy should fit within.
	 * @return A star at its target radius; `Galaxy` inflates the starting radius itself, since
	 * collapsing from a diffuse cloud is common to every morphology.
	 */
	virtual Star generateStar(std::mt19937& random, float galaxyRadius) const = 0;

	/**
	 * @brief Maps a star's current polar orbital state to a local 2D position.
	 *
	 * @param star Star to place; only its radius and angle are read.
	 * @return Local position, relative to the galaxy's center.
	 */
	virtual gl2d::Vec2 toLocalPosition(const Star& star) const = 0;

	/**
	 * @brief Short on-screen label identifying this morphology.
	 *
	 * @return A label naming this morphology.
	 */
	virtual const char* name() const = 0;
};

/**
 * @brief Dispersion-supported spheroid: stars fill a flattened ellipse with no preferred angle and
 * near-zero net rotation (random-signed angular velocity per star), the way a real elliptical
 * galaxy is held up by random stellar orbits rather than ordered spin.
 */
class EllipticalMorphology : public GalaxyMorphology {
public:
	/**
	 * @brief Builds an elliptical morphology.
	 *
	 * @param flattening Ratio of the minor to major axis (1 is a circle, smaller is more elongated).
	 */
	explicit EllipticalMorphology(float flattening) : flattening(flattening) {
	}

	Star generateStar(std::mt19937& random, float galaxyRadius) const override {
		std::uniform_real_distribution<float> radiusFractionRange(0.0f, 1.0f);
		std::uniform_real_distribution<float> angleRange(0.0f, 2.0f * gl2d::PI);
		std::uniform_real_distribution<float> dispersionRange(-DISPERSION_SPEED, DISPERSION_SPEED);

		/* Steeper falloff than the spiral disk below -- ellipticals are more centrally
		 * concentrated (roughly a de Vaucouleurs profile). */
		float radiusFraction = std::pow(radiusFractionRange(random), 2.6f);

		Star star;
		star.targetRadius = galaxyRadius * radiusFraction;
		star.angle = angleRange(random);
		/* Random sign: no preferred rotation direction, unlike the spiral's ordered spin. */
		star.angularVelocity = dispersionRange(random);

		/* Old population, uniformly biased toward the cool/red end regardless of radius -- real
		 * ellipticals show almost no color gradient with radius, unlike a spiral's disk. The
		 * per-star jitter in pickStarColor still spreads this into a visible mix of white, yellow,
		 * orange and red points rather than one flat tint. */
		star.color = pickStarColor(random, OLD_POPULATION_HOT_BIAS);

		return star;
	}

	gl2d::Vec2 toLocalPosition(const Star& star) const override {
		return gl2d::Vec2(star.radius * std::cos(star.angle), star.radius * std::sin(star.angle) * flattening);
	}

	const char* name() const override {
		return "Galaxie elliptique";
	}

private:
	static constexpr float DISPERSION_SPEED = 0.35f;
	static constexpr float OLD_POPULATION_HOT_BIAS = 0.15f;

	float flattening;
};

/**
 * @brief Rotation-supported disk: a small, round, isotropic bulge (no arm structure of its own --
 * every real spiral winds its arms around one of these, not a bare point) plus a disk population
 * seeded along a handful of logarithmic arms (constant pitch angle, the shape a real grand-design
 * spiral's arms trace). Every star orbits the same way, with angular velocity from a flat rotation
 * curve (orbital speed roughly constant with radius, so angular speed is speed / radius) -- the
 * same differential rotation that winds a real disk's arms tighter over time.
 */
class SpiralMorphology : public GalaxyMorphology {
public:
	/**
	 * @brief Builds a spiral morphology.
	 *
	 * @param armCount Number of spiral arms.
	 * @param pitchAngleDegrees How tightly the arms wind: the constant angle between an arm and a
	 * circle at that radius (smaller winds tighter, larger opens the arms up).
	 * @param rotationSpeed Flat-rotation-curve orbital speed shared by every star, in pixels/second.
	 */
	SpiralMorphology(int armCount, float pitchAngleDegrees, float rotationSpeed) :
			armCount(armCount), pitchAngleDegrees(pitchAngleDegrees), rotationSpeed(rotationSpeed) {
	}

	Star generateStar(std::mt19937& random, float galaxyRadius) const override {
		std::uniform_real_distribution<float> radiusFractionRange(0.0f, 1.0f);
		std::bernoulli_distribution isBulgeStarRange(BULGE_FRACTION);

		float radius;
		float angle;
		float hotBias;

		if (isBulgeStarRange(random)) {
			std::uniform_real_distribution<float> angleRange(0.0f, 2.0f * gl2d::PI);

			/* Steeply concentrated and isotropic, unlike the disk below -- a round bulge with
			 * no preferred angle, the way a real spiral's central bulge looks much like a small
			 * elliptical galaxy sitting at the disk's center. Only floored to POSITION_EPSILON
			 * (not clamped to any larger radius), so the bulge is a filled disk rather than a
			 * ring -- most stars really do belong near its very center. */
			float bulgeRadiusFraction = std::pow(radiusFractionRange(random), BULGE_CONCENTRATION);
			radius = std::max(galaxyRadius * BULGE_RADIUS_FRACTION * bulgeRadiusFraction, POSITION_EPSILON);
			angle = angleRange(random);
			hotBias = BULGE_HOT_BIAS;
		} else {
			std::uniform_int_distribution<int> armIndexRange(0, armCount - 1);
			std::uniform_real_distribution<float> scatterDegreesRange(-ARM_SCATTER_DEGREES, ARM_SCATTER_DEGREES);

			/* Lighter concentration than the bulge above -- an exponential-ish disk profile,
			 * with plenty of stars still reaching out toward the rim to trace the arms. Only
			 * floored to POSITION_EPSILON, the same reasoning as the bulge above. */
			float radiusFraction = std::pow(radiusFractionRange(random), DISK_CONCENTRATION);
			radius = std::max(galaxyRadius * radiusFraction, POSITION_EPSILON);

			/* Logarithmic spiral: theta(r) = ln(r / r0) / tan(pitch), r0 an arbitrary small
			 * reference radius (not a floor on the star's own position -- radius can sit well
			 * inside it, the arm just curls the other way there). A constant pitch angle keeps
			 * the arms a fixed shape from bulge to rim, instead of winding tighter and tighter
			 * near the center the way a constant-angle-per-pixel spiral would. */
			float armBaseDegrees =
					static_cast<float>(armIndexRange(random)) * (360.0f / static_cast<float>(armCount));
			float windRadians =
					std::log(radius / SPIRAL_REFERENCE_RADIUS) / std::tan(gl2d::toRadians(pitchAngleDegrees));
			angle = gl2d::toRadians(armBaseDegrees) + windRadians + gl2d::toRadians(scatterDegreesRange(random));

			/* Young, blue-white stars trace the arms; further in, disk stars shade back toward
			 * the bulge's older, yellower population, the same color gradient a real spiral
			 * galaxy shows. */
			hotBias = BULGE_HOT_BIAS + (ARM_HOT_BIAS - BULGE_HOT_BIAS) * radiusFraction;
		}

		Star star;
		star.targetRadius = radius;
		star.angle = angle;
		/* Same sign for every star: ordered rotation, unlike the elliptical's random dispersion.
		 * Floored to ANGULAR_SOFTENING_RADIUS (well above POSITION_EPSILON) so the handful of
		 * stars generated very close to the center don't spin absurdly fast -- this only caps
		 * their speed, it does not move them. */
		star.angularVelocity = rotationSpeed / std::max(radius, ANGULAR_SOFTENING_RADIUS);
		star.color = pickStarColor(random, hotBias);

		return star;
	}

	gl2d::Vec2 toLocalPosition(const Star& star) const override {
		return gl2d::Vec2(star.radius * std::cos(star.angle), star.radius * std::sin(star.angle));
	}

	const char* name() const override {
		return "Galaxie spirale";
	}

private:
	static constexpr float ARM_SCATTER_DEGREES = 14.0f;
	static constexpr float BULGE_HOT_BIAS = 0.15f;
	static constexpr float ARM_HOT_BIAS = 0.85f;
	static constexpr float BULGE_FRACTION = 0.22f;
	static constexpr float BULGE_RADIUS_FRACTION = 0.4f;
	static constexpr float BULGE_CONCENTRATION = 2.4f;
	static constexpr float DISK_CONCENTRATION = 1.6f;
	static constexpr float POSITION_EPSILON = 1.0f;
	static constexpr float SPIRAL_REFERENCE_RADIUS = 10.0f;
	static constexpr float ANGULAR_SOFTENING_RADIUS = 20.0f;

	int armCount;
	float pitchAngleDegrees;
	float rotationSpeed;
};

/**
 * @brief One evolving galaxy: owns a star field generated by an injected `GalaxyMorphology`,
 * collapses each star from an inflated starting radius toward its target orbit, integrates its
 * angle, and draws the result as a single point cloud. Everything shape-specific lives behind
 * `morphology` -- `Galaxy` has no idea whether it is hosting an ellipse or a spiral, so it stays
 * unchanged no matter how many morphologies exist.
 */
class Galaxy {
public:
	/**
	 * @brief Builds a galaxy and seeds its star field.
	 *
	 * @param center World position of the galaxy's center.
	 * @param morphology Morphology strategy that shapes this galaxy; ownership is taken.
	 * @param starCount Number of stars to generate.
	 * @param radius Settled radius, in pixels, passed on to the morphology.
	 * @param random Shared random engine to draw from.
	 */
	Galaxy(const gl2d::Vec2& center, std::unique_ptr<GalaxyMorphology> morphology, std::size_t starCount,
			float radius, std::mt19937& random) :
			center(center), morphology(std::move(morphology)), points(gl2d::PrimitiveType::Points) {
		std::uniform_real_distribution<float> cloudInflationRange(1.8f, 3.4f);

		stars.reserve(starCount);
		for (std::size_t i = 0; i < starCount; ++i) {
			Star star = this->morphology->generateStar(random, radius);
			star.radius = star.targetRadius * cloudInflationRange(random);
			stars.push_back(star);
		}

		points.resize(starCount);
		points.setPosition(center);
	}

	/**
	 * @brief Advances every star's collapse toward its target radius and its orbital angle.
	 *
	 * @param dt Elapsed time, in seconds, since the previous update.
	 */
	void update(float dt) {
		for (Star& star : stars) {
			star.radius += (star.targetRadius - star.radius) * SETTLE_RATE * dt;
			star.angle += star.angularVelocity * dt;
		}
	}

	/**
	 * @brief Rebuilds this galaxy's point cloud from current star state and draws it.
	 *
	 * @param window Render window to draw into.
	 */
	void draw(gl2d::RenderWindow& window) {
		for (std::size_t i = 0; i < stars.size(); ++i) {
			points[i] = gl2d::Vertex(morphology->toLocalPosition(stars[i]), stars[i].color);
		}

		/* Additive blending: overlapping stars brighten instead of occluding, the glow a real
		 * starfield photograph has. */
		window.draw(points, gl2d::BlendMode::ADD);
	}

	/**
	 * @brief Gets this galaxy's morphology label.
	 *
	 * @return The label its `GalaxyMorphology` reports.
	 */
	const char* name() const {
		return morphology->name();
	}

private:
	gl2d::Vec2 center;
	std::unique_ptr<GalaxyMorphology> morphology;
	std::vector<Star> stars;
	gl2d::PrimitiveArray points;
};

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d galaxies", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	std::mt19937 random(std::random_device{}());

	std::vector<gl2d::Vec2> centers{ gl2d::Vec2(340.0f, 400.0f), gl2d::Vec2(940.0f, 400.0f) };

	std::vector<std::unique_ptr<Galaxy>> galaxies;
	galaxies.push_back(std::make_unique<Galaxy>(
			centers[0], std::make_unique<EllipticalMorphology>(0.55f), STAR_COUNT, GALAXY_RADIUS, random));
	galaxies.push_back(std::make_unique<Galaxy>(centers[1],
			std::make_unique<SpiralMorphology>(2, 18.0f, 20.0f), STAR_COUNT, GALAXY_RADIUS, random));

	auto font = std::make_shared<gl2d::Font>("assets/Fluctuation.otf");

	gl2d::Text titleText(font, "Formation de galaxies", 32.0f);
	titleText.setColor(gl2d::Color(230, 230, 235));
	titleText.setPosition(gl2d::Vec2(30.0f, 20.0f));

	std::vector<gl2d::Text> labels;
	for (std::size_t i = 0; i < galaxies.size(); ++i) {
		labels.emplace_back(font, galaxies[i]->name(), 22.0f);
		labels[i].setColor(gl2d::Color(205, 205, 215));
		labels[i].setPosition(gl2d::Vec2(
				centers[i].x - labels[i].getLocalBounds().width / 2.0f, centers[i].y - GALAXY_RADIUS - 46.0f));
	}

	const float FPS_TEXT_MARGIN = 30.0f;
	gl2d::Text fpsText(font, "FPS: --", 22.0f);
	fpsText.setColor(gl2d::Color(205, 205, 215));
	fpsText.setPosition(gl2d::Vec2(
			static_cast<float>(window.getWidth()) - fpsText.getLocalBounds().width - FPS_TEXT_MARGIN, FPS_TEXT_MARGIN));

	gl2d::Clock frameClock;
	float fpsAccumulator = 0.0f;
	int fpsFrameCount = 0;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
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
			fpsText.setPosition(gl2d::Vec2(
					static_cast<float>(window.getWidth()) - fpsText.getLocalBounds().width - FPS_TEXT_MARGIN,
					FPS_TEXT_MARGIN));

			fpsAccumulator = 0.0f;
			fpsFrameCount = 0;
		}

		for (auto& galaxy : galaxies) {
			galaxy->update(dt);
		}

		window.clear(gl2d::Color(6, 6, 14));

		window.draw(titleText);
		window.draw(fpsText);
		for (const gl2d::Text& label : labels) {
			window.draw(label);
		}
		for (auto& galaxy : galaxies) {
			galaxy->draw(window);
		}

		window.display();
	}

	return 0;
}
