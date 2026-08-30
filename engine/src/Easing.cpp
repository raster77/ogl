#include "gl2d/Easing.hpp"

#include "gl2d/Math.hpp"

#include <cmath>

namespace gl2d {

namespace {

float quadIn(float t) {
	return t * t;
}

float quadOut(float t) {
	return t * (2.0f - t);
}

float quadInOut(float t) {
	return t < 0.5f ? 2.0f * t * t : -1.0f + (4.0f - 2.0f * t) * t;
}

float cubicIn(float t) {
	return t * t * t;
}

float cubicOut(float t) {
	float f = t - 1.0f;
	return f * f * f + 1.0f;
}

float cubicInOut(float t) {
	if (t < 0.5f) {
		return 4.0f * t * t * t;
	}

	float f = t - 1.0f;
	return 1.0f + 4.0f * f * f * f;
}

float sineIn(float t) {
	return 1.0f - std::cos(t * PI * 0.5f);
}

float sineOut(float t) {
	return std::sin(t * PI * 0.5f);
}

float sineInOut(float t) {
	return -0.5f * (std::cos(PI * t) - 1.0f);
}

} /* namespace */

/* Deliberately no default label: -Wswitch then flags any Easing curve added later without an entry
 * here, instead of letting it silently fall back to linear -- the same reasoning as
 * shaderDataTypeInfo's switch in Buffer.cpp. */
float applyEasing(Easing easing, float t) {
	switch (easing) {
		case Easing::Linear:     return t;
		case Easing::QuadIn:     return quadIn(t);
		case Easing::QuadOut:    return quadOut(t);
		case Easing::QuadInOut:  return quadInOut(t);
		case Easing::CubicIn:    return cubicIn(t);
		case Easing::CubicOut:   return cubicOut(t);
		case Easing::CubicInOut: return cubicInOut(t);
		case Easing::SineIn:     return sineIn(t);
		case Easing::SineOut:    return sineOut(t);
		case Easing::SineInOut:  return sineInOut(t);
	}

	return t;
}

} /* namespace gl2d */
