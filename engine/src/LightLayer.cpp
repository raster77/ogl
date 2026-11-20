#include "gl2d/LightLayer.hpp"

#include "gl2d/BlendMode.hpp"
#include "gl2d/PrimitiveArray.hpp"
#include "gl2d/RenderWindow.hpp"
#include "gl2d/Texture.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

namespace gl2d {

/* Adds the scratch target's rgb to the light map as it is, whatever the scratch's alpha. */
static constexpr BlendMode ACCUMULATE(BlendMode::Factor::One, BlendMode::Factor::One);

/* One light is one quad of side 2 * radius, centered on the light: v_TexCoord in [0, 1] maps to
 * p in [-1, 1], with the light at the origin and the quad's local +X as its direction (the quad is
 * rotated by the light's rotation, so no angle is passed in).
 *
 * The fall-off is exactly 0 at the quad's edge and the output alpha is 1, so BlendMode::ADD
 * (SrcAlpha, One) reduces to dst + src. A cone is a smoothstep on cos(angle from the axis):
 * u_ConeOuter is the cosine of the half angle (fully dark below it), u_ConeInner the cosine where
 * it is fully lit. An omnidirectional light passes outer = -2, inner = -1.5, which every cosine
 * clears, so there is no branch. */
static const char* LIGHT_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform float u_Intensity;
uniform float u_Falloff;
uniform float u_ConeOuter;
uniform float u_ConeInner;

void main()
{
	vec2 p = v_TexCoord * 2.0 - 1.0;
	float d = length(p);
	float attenuation = pow(clamp(1.0 - d, 0.0, 1.0), u_Falloff);

	float cone = 1.0;
	if (d > 0.0) {
		cone = smoothstep(u_ConeOuter, u_ConeInner, p.x / d);
	}

	/* u_Texture is the white texture: sampling it keeps the sampler the contract requires alive
	 * (an unused uniform is optimized out, and the renderer would log it as missing). */
	float white = texture(u_Texture, v_TexCoord).a;
	o_Color = vec4(v_Color.rgb * (u_Intensity * attenuation * cone * white), 1.0);
}
)";

LightLayer::LightLayer(uint32_t width, uint32_t height) :
		lightMap(std::make_unique<RenderTexture>(width, height, Texture2D::Format::RGBA16F, false)),
		lightShader(std::make_shared<Shader>(RenderWindow::getDefaultVertexSource(),
				LIGHT_FRAGMENT_SOURCE)),
		ambientColor(Color::BLACK) {
}

bool LightLayer::isValid() const {
	return lightMap && lightMap->isValid() && lightShader && lightShader->isValid();
}

void LightLayer::resize(uint32_t width, uint32_t height) {
	if (width == 0 || height == 0) {
		return;
	}

	if (lightMap && lightMap->getWidth() == width && lightMap->getHeight() == height) {
		return;
	}

	lightMap = std::make_unique<RenderTexture>(width, height, Texture2D::Format::RGBA16F, false);

	/* Reallocated lazily at the new size by the next shadowed light, which may now succeed. */
	scratch.reset();
	scratchFailed = false;
}

void LightLayer::setAmbientColor(const Color& newColor) {
	ambientColor = newColor;
}

const Color& LightLayer::getAmbientColor() const {
	return ambientColor;
}

void LightLayer::addLight(const Light& light) {
	if (std::find(lights.begin(), lights.end(), &light) == lights.end()) {
		lights.push_back(&light);
	}
}

void LightLayer::removeLight(const Light& light) {
	lights.erase(std::remove(lights.begin(), lights.end(), &light), lights.end());
}

void LightLayer::clearLights() {
	lights.clear();
}

std::size_t LightLayer::getLightCount() const {
	return lights.size();
}

void LightLayer::addOccluder(const Occluder& occluder) {
	if (std::find(occluders.begin(), occluders.end(), &occluder) == occluders.end()) {
		occluders.push_back(&occluder);
	}
}

void LightLayer::removeOccluder(const Occluder& occluder) {
	occluders.erase(std::remove(occluders.begin(), occluders.end(), &occluder), occluders.end());
}

void LightLayer::clearOccluders() {
	occluders.clear();
}

std::size_t LightLayer::getOccluderCount() const {
	return occluders.size();
}

void LightLayer::drawLight(RenderWindow& window, const Light& light) {
	const float DEGREES_TO_RADIANS = std::numbers::pi_v<float> / 180.0f;
	float radius = light.getRadius();

	/* A zero-width cone lights nothing, and its smoothstep edges would coincide (undefined in GLSL). */
	if (light.getConeAngle() <= 0.0f) {
		return;
	}

	float outer = -2.0f;
	float inner = -1.5f;
	if (light.getConeAngle() < 360.0f) {
		float halfAngle = light.getConeAngle() * 0.5f * DEGREES_TO_RADIANS;
		outer = std::cos(halfAngle);
		/* smoothstep(e0, e1, x) is undefined for e0 == e1: keep a hard edge a hair wide. */
		inner = std::min(1.0f, std::max(std::cos(halfAngle * (1.0f - light.getConeSoftness())),
				outer + 0.001f));
	}

	lightShader->setFloat("u_Intensity", light.getIntensity());
	lightShader->setFloat("u_Falloff", light.getFalloff());
	lightShader->setFloat("u_ConeOuter", outer);
	lightShader->setFloat("u_ConeInner", inner);

	/* drawQuad called outside any RenderWindow::draw takes the immediate path, so the uniforms
	 * above are the ones in effect when this light's draw call is issued. */
	Mat4 transform = Mat4::translatedBy(light.getGlobalTransform(), Vec2(-radius, -radius));
	window.drawQuad(transform, Vec2(2.0f * radius, 2.0f * radius), light.getColor(), nullptr,
			lightShader, BlendMode::ADD);
}

/**
 * @brief Gives the distance from a point to a segment.
 *
 * @param point Point measured from.
 * @param a First end of the segment.
 * @param b Second end of the segment.
 * @return The distance to the closest point of the segment.
 */
static float distanceToSegment(const Vec2& point, const Vec2& a, const Vec2& b) {
	Vec2 edge = b - a;
	float lengthSquared = edge.x * edge.x + edge.y * edge.y;

	float t = 0.0f;
	if (lengthSquared > 0.0f) {
		Vec2 toPoint = point - a;
		t = std::clamp((toPoint.x * edge.x + toPoint.y * edge.y) / lengthSquared, 0.0f, 1.0f);
	}

	Vec2 closest = a + edge * t;
	return std::sqrt((point.x - closest.x) * (point.x - closest.x)
			+ (point.y - closest.y) * (point.y - closest.y));
}

/**
 * @brief Tells whether a point lies inside a polygon, by ray casting.
 *
 * @param polygon Polygon's points, in either winding.
 * @param point Point to test.
 * @return `true` if the point is inside.
 */
static bool containsPoint(const std::vector<Vec2>& polygon, const Vec2& point) {
	bool inside = false;
	for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
		const Vec2& a = polygon[i];
		const Vec2& b = polygon[j];
		if ((a.y > point.y) != (b.y > point.y)
				&& point.x < (b.x - a.x) * (point.y - a.y) / (b.y - a.y) + a.x) {
			inside = !inside;
		}
	}
	return inside;
}

void LightLayer::buildShadowVertices(const Light& light) {
	shadowVertices.clear();

	Mat4 lightTransform = light.getGlobalTransform();
	Vec3 origin = transformPoint2D(lightTransform, 0.0f, 0.0f);
	Vec3 reachX = transformPoint2D(lightTransform, light.getRadius(), 0.0f);
	Vec3 reachY = transformPoint2D(lightTransform, 0.0f, light.getRadius());
	Vec2 lightPosition(origin.x, origin.y);

	/* The light's radius once its transform's scale is applied, so an occluder is only considered
	 * when it can actually shadow something the light reaches. Under a non-uniform scale the quad
	 * is an ellipse's box: its farthest reach is the longer of its two axes, not always the X one. */
	float radiusX = std::sqrt((reachX.x - origin.x) * (reachX.x - origin.x)
			+ (reachX.y - origin.y) * (reachX.y - origin.y));
	float radiusY = std::sqrt((reachY.x - origin.x) * (reachY.x - origin.x)
			+ (reachY.y - origin.y) * (reachY.y - origin.y));
	float radius = std::max(radiusX, radiusY);

	/* Long enough that the far edge of a volume lies past the light's reach from any point of the
	 * occluder that is itself within it. */
	float extrusion = 2.0f * radius;
	const Color black(0, 0, 0, 255);

	for (const Occluder* occluder : occluders) {
		/* Same result as Occluder::getGlobalPoints, into a buffer kept across calls. */
		Mat4 occluderTransform = occluder->getGlobalTransform();
		std::size_t count = occluder->getPointCount();
		occluderPoints.clear();
		for (std::size_t i = 0; i < count; ++i) {
			Vec2 local = occluder->getPoint(i);
			Vec3 world = transformPoint2D(occluderTransform, local.x, local.y);
			occluderPoints.emplace_back(world.x, world.y);
		}
		const std::vector<Vec2>& points = occluderPoints;
		if (count < 3) {
			continue;
		}

		/* From inside, every edge faces away at once and the volumes would blanket the light. */
		if (containsPoint(points, lightPosition)) {
			continue;
		}

		bool inReach = false;

		/* The shoelace sum's sign is the winding. It is taken in world space, since a mirroring
		 * transform (a negative scale) flips it. */
		float area = 0.0f;
		for (std::size_t i = 0; i < count; ++i) {
			const Vec2& a = points[i];
			const Vec2& b = points[(i + 1) % count];
			area += a.x * b.y - b.x * a.y;
		}
		float winding = area >= 0.0f ? 1.0f : -1.0f;

		for (std::size_t i = 0; i < count; ++i) {
			const Vec2& a = points[i];
			const Vec2& b = points[(i + 1) % count];

			if (distanceToSegment(lightPosition, a, b) > radius) {
				continue;
			}
			inReach = true;

			/* Outward normal of the edge. Facing away from the light, i.e. the light on its inner
			 * side, is what makes it the far side of the occluder: the shadow starts there. */
			Vec2 edge = b - a;
			Vec2 normal(edge.y * winding, -edge.x * winding);
			Vec2 toLight = lightPosition - a;
			if (normal.x * toLight.x + normal.y * toLight.y >= 0.0f) {
				continue;
			}

			Vec2 fromA = a - lightPosition;
			Vec2 fromB = b - lightPosition;
			float lengthA = std::sqrt(fromA.x * fromA.x + fromA.y * fromA.y);
			float lengthB = std::sqrt(fromB.x * fromB.x + fromB.y * fromB.y);
			if (lengthA <= 0.0f || lengthB <= 0.0f) {
				continue;
			}

			/* The volume is the wedge behind the edge, closed by far points all at one distance from
			 * the light. Joining farA to farB directly would not do: an edge seen under an angle theta
			 * puts that chord at only farDistance * cos(theta / 2) from the light, so a long wall right
			 * next to it (theta near 180 degrees) would leave everything past the chord lit. A third far
			 * point on the bisector splits the wedge in two, each under 90 degrees, so each chord stays
			 * at least farDistance * cos(45 degrees) > radius away -- outside the light's reach. */
			Vec2 directionA = fromA * (1.0f / lengthA);
			Vec2 directionB = fromB * (1.0f / lengthB);
			Vec2 bisector = directionA + directionB;
			float bisectorLength = std::sqrt(bisector.x * bisector.x + bisector.y * bisector.y);
			if (bisectorLength <= 0.0f) {
				/* a and b exactly opposite: the light lies on the edge, which faces neither way. */
				continue;
			}
			Vec2 directionMid = bisector * (1.0f / bisectorLength);

			float farDistance = std::max(lengthA, lengthB) + extrusion;
			Vec2 farA = lightPosition + directionA * farDistance;
			Vec2 farB = lightPosition + directionB * farDistance;
			Vec2 farMid = lightPosition + directionMid * farDistance;

			/* A fan from a over the convex pentagon a, b, farB, farMid, farA. */
			shadowVertices.emplace_back(a, black);
			shadowVertices.emplace_back(b, black);
			shadowVertices.emplace_back(farB, black);
			shadowVertices.emplace_back(a, black);
			shadowVertices.emplace_back(farB, black);
			shadowVertices.emplace_back(farMid, black);
			shadowVertices.emplace_back(a, black);
			shadowVertices.emplace_back(farMid, black);
			shadowVertices.emplace_back(farA, black);
		}

		/* The occluder's own area, in the same black. Only when some edge is within the light's reach:
		 * the light cannot touch a body it does not get near. */
		if (occluder->getBlocksBody() && inReach) {
			const std::vector<std::size_t>& triangles = occluder->getTriangles();
			for (std::size_t index : triangles) {
				shadowVertices.emplace_back(points[index], black);
			}
		}
	}
}

void LightLayer::render(RenderWindow& window, const View& view) {
	if (!isValid()) {
		return;
	}

	/* The scissor test clips clear() as well as drawing: the caller's would crop the ambient fill. It
	 * is suspended here and put back at the end, as PostProcessChain does around its passes. */
	std::optional<IntRect> callerScissor = window.getScissor();
	window.resetScissor();

	/* clear() switches the target (flushing what the scene left pending into the window first), so
	 * the view is set after it: RenderWindow::setView(RenderTexture&) flushes under the *active*
	 * target. The alpha is forced opaque, since the composite multiplies alpha too. */
	window.clear(*lightMap, Color(ambientColor.r, ambientColor.g, ambientColor.b, 255));
	window.setView(*lightMap, view);

	int mapWidth = static_cast<int>(lightMap->getWidth());
	int mapHeight = static_cast<int>(lightMap->getHeight());
	Vec2 mapSize(static_cast<float>(mapWidth), static_cast<float>(mapHeight));

	for (const Light* light : lights) {
		if (light->getRadius() <= 0.0f || light->getIntensity() <= 0.0f) {
			continue;
		}

		bool shadowed = false;
		if (light->getCastShadows() && !occluders.empty()) {
			buildShadowVertices(*light);
			shadowed = !shadowVertices.empty();
		}

		/* One attempt per size: RenderTexture logs its own failure, and retrying for every shadowed
		 * light of every frame would only repeat it. Such a light is then drawn unshadowed. */
		if (shadowed && !scratch && !scratchFailed) {
			scratch = std::make_unique<RenderTexture>(lightMap->getWidth(), lightMap->getHeight(),
					Texture2D::Format::RGBA16F, false);
			if (!scratch->isValid()) {
				scratch.reset();
				scratchFailed = true;
			}
		}

		if (!shadowed || !scratch) {
			drawLight(window, *light);
			continue;
		}

		/* The light's bounding box on the light map, in pixels: the four corners of its quad through
		 * the active view (the lightMap, whose view is the scene's), so a rotated view still gets a box
		 * that holds it. Everything below is scissored to it. */
		float radius = light->getRadius();
		Mat4 quad = light->getGlobalTransform();
		float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
		for (int corner = 0; corner < 4; ++corner) {
			Vec3 world = transformPoint2D(quad, (corner & 1) ? radius : -radius, (corner & 2) ? radius : -radius);
			Vec2 pixel = window.mapCoordsToActiveTargetPixel(Vec2(world.x, world.y));
			minX = std::min(minX, pixel.x);
			maxX = std::max(maxX, pixel.x);
			minY = std::min(minY, pixel.y);
			maxY = std::max(maxY, pixel.y);
		}

		auto toRect = [&](int margin) {
			int left = std::max(0, static_cast<int>(std::floor(minX)) - margin);
			int top = std::max(0, static_cast<int>(std::floor(minY)) - margin);
			int right = std::min(mapWidth, static_cast<int>(std::ceil(maxX)) + margin);
			int bottom = std::min(mapHeight, static_cast<int>(std::ceil(maxY)) + margin);
			return IntRect(left, top, std::max(0, right - left), std::max(0, bottom - top));
		};

		/* Off screen: nothing of this light lands on the map. */
		IntRect box = toRect(0);
		if (box.width == 0 || box.height == 0) {
			continue;
		}

		/* A blur of reach R is wrong within R of the edge of the region it runs in -- it reads texels
		 * the scissor kept it from writing -- and two passes chain that to 2R. Running everything in
		 * the box grown by 2R leaves the box itself correct, which is all that is added below. */
		float softness = light->getShadowSoftness();
		int margin = softness > 0.0f ? static_cast<int>(std::ceil(2.0f * softness)) : 0;

		/* The light alone, on black, then its shadows painted over it in black (BlendMode::NONE
		 * overwrites): only then added to the light map, so the shadow takes away this light's own
		 * contribution and nothing else. Alpha starts at 0 so the quad leaves it at exactly 1 where
		 * it lands; the add below ignores it anyway. */
		window.setScissor(toRect(margin));
		window.clear(*scratch, Color(0, 0, 0, 0));
		window.setView(*scratch, view);
		drawLight(window, *light);
		window.drawPrimitives(Mat4::identity(), shadowVertices.data(), shadowVertices.size(),
				PrimitiveType::Triangles, nullptr, BlendMode::NONE);
		window.display(*scratch);

		if (softness > 0.0f) {
			/* BlurEffect reaches 8 taps either side of a pixel, `radius` texels apart. In place is legal
			 * (see BlurEffect::run). */
			shadowBlur.setRadius(softness / 8.0f);
			shadowBlur.run(window, scratch->getTexture(), *scratch);
		}

		/* Back onto the light map, through a view of its own size so the scratch lands texel for
		 * texel, inside the box only; the scene view is restored afterwards, which flushes the add
		 * (under the scissor still in force) before the scissor is dropped. */
		window.setRenderTarget(*lightMap);
		window.setView(*lightMap, View(mapSize * 0.5f, mapSize));
		window.setScissor(box);
		window.drawQuad(Mat4::identity(), mapSize, Color::WHITE, scratch->getTexture(), nullptr,
				ACCUMULATE);
		window.setView(*lightMap, view);
		window.resetScissor();
	}

	window.display(*lightMap);
	window.setRenderTarget();

	if (callerScissor) {
		window.setScissor(*callerScissor);
	}
}

void LightLayer::composite(RenderWindow& window) {
	if (!isValid()) {
		return;
	}

	Vec2 size(static_cast<float>(lightMap->getWidth()), static_cast<float>(lightMap->getHeight()));

	View previous = window.getView();
	window.setView(View(size * 0.5f, size));
	window.drawQuad(Mat4::identity(), size, Color::WHITE, lightMap->getTexture(), nullptr,
			BlendMode::MULTIPLY);
	/* Restoring the view flushes the multiply quad under the light map's view first. */
	window.setView(previous);
}

std::shared_ptr<Texture2D> LightLayer::getLightMap() const {
	return lightMap ? lightMap->getTexture() : nullptr;
}

} /* namespace gl2d */
