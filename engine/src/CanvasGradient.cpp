#include "gl2d/CanvasGradient.hpp"

#include "gl2d/Tween.hpp"

#include <algorithm>
#include <cmath>

namespace gl2d {

CanvasGradient::CanvasGradient(float x0, float y0, float x1, float y1) :
		start(x0, y0), end(x1, y1) {
}

CanvasGradient::CanvasGradient(float x0, float y0, float r0, float x1, float y1, float r1) :
		radial(true), start(x0, y0), end(x1, y1), startRadius(std::max(r0, 0.0f)),
		endRadius(std::max(r1, 0.0f)) {
}

void CanvasGradient::addColorStop(float offset, const Color& color) {
	/* A non-finite offset would break the sorted order upper_bound relies on; the real API throws. */
	if (!std::isfinite(offset)) {
		return;
	}

	float clamped = std::clamp(offset, 0.0f, 1.0f);
	auto insertionPoint = std::upper_bound(stops.begin(), stops.end(), clamped,
			[](float value, const Stop& stop) { return value < stop.offset; });
	stops.insert(insertionPoint, Stop{clamped, color});
}

Color CanvasGradient::colorAt(float t) const {
	if (stops.empty()) {
		return Color::NO_COLOR;
	}

	float clamped = std::clamp(t, 0.0f, 1.0f);
	if (clamped <= stops.front().offset) {
		return stops.front().color;
	}
	if (clamped >= stops.back().offset) {
		return stops.back().color;
	}

	for (std::size_t i = 1; i < stops.size(); ++i) {
		if (clamped <= stops[i].offset) {
			const Stop& previous = stops[i - 1];
			const Stop& next = stops[i];
			float span = next.offset - previous.offset;
			float localT = span > 0.0f ? (clamped - previous.offset) / span : 0.0f;
			return lerp(previous.color, next.color, localT);
		}
	}

	return stops.back().color;
}

bool CanvasGradient::canBeTranslucent() const {
	if (radial || stops.empty()) {
		return true;
	}

	for (const Stop& stop : stops) {
		if (stop.color.a < 255) {
			return true;
		}
	}
	return false;
}

Color CanvasGradient::sample(const Vec2& point) const {
	if (!radial) {
		Vec2 axis = end - start;
		float axisLengthSquared = axis.x * axis.x + axis.y * axis.y;
		if (axisLengthSquared == 0.0f) {
			return colorAt(0.0f);
		}

		Vec2 toPoint = point - start;
		float t = (toPoint.x * axis.x + toPoint.y * axis.y) / axisLengthSquared;
		return colorAt(t);
	}

	/* Two-circle ("conical") radial gradient: find the largest t for which the point lies on the
	 * circle interpolated between the start and end circles, i.e. solve
	 * |point - lerp(start, end, t)| == lerp(r0, r1, t) for t. Squaring both sides turns it into a
	 * quadratic a*t^2 - 2*b*t + c = 0 in the circle centers/radii, the standard construction (see
	 * e.g. Skia's two-point conical gradient shader). */
	Vec2 centerDelta = end - start;
	float radiusDelta = endRadius - startRadius;
	Vec2 pointDelta = point - start;

	float a = centerDelta.x * centerDelta.x + centerDelta.y * centerDelta.y
			- radiusDelta * radiusDelta;
	float b = pointDelta.x * centerDelta.x + pointDelta.y * centerDelta.y
			+ startRadius * radiusDelta;
	float c = pointDelta.x * pointDelta.x + pointDelta.y * pointDelta.y
			- startRadius * startRadius;

	auto radiusAt = [&](float t) { return startRadius + t * radiusDelta; };

	constexpr float EPSILON = 1e-6f;
	if (std::abs(a) < EPSILON) {
		/* Equal radii (a cylinder, not a cone) or the point sits exactly on the cone's apex --
		 * degenerates to the quadratic's linear case, -2*b*t + c = 0. */
		if (std::abs(b) < EPSILON) {
			return Color::NO_COLOR;
		}
		float t = c / (2.0f * b);
		return radiusAt(t) >= 0.0f ? colorAt(t) : Color::NO_COLOR;
	}

	float discriminant = b * b - a * c;
	if (discriminant < 0.0f) {
		return Color::NO_COLOR;
	}

	float root = std::sqrt(discriminant);
	float t0 = (b + root) / a;
	float t1 = (b - root) / a;

	/* The real API paints with the larger valid t -- the circle "in front" -- so it is tried
	 * first, falling back to the smaller one only if the larger doesn't correspond to a
	 * non-negative radius. */
	float greater = std::max(t0, t1);
	float lesser = std::min(t0, t1);
	if (radiusAt(greater) >= 0.0f) {
		return colorAt(greater);
	}
	if (radiusAt(lesser) >= 0.0f) {
		return colorAt(lesser);
	}

	return Color::NO_COLOR;
}

} /* namespace gl2d */
