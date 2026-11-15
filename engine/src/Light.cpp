#include "gl2d/Light.hpp"

#include <algorithm>

namespace gl2d {

Light::Light(float radius, const Color& color) :
		color(color), intensity(1.0f), radius(std::max(0.0f, radius)), falloff(2.0f), coneAngle(360.0f),
		coneSoftness(0.25f), castShadows(true), shadowSoftness(0.0f) {
}

void Light::setColor(const Color& newColor) {
	color = newColor;
}

const Color& Light::getColor() const {
	return color;
}

void Light::setIntensity(float newIntensity) {
	intensity = std::max(0.0f, newIntensity);
}

float Light::getIntensity() const {
	return intensity;
}

void Light::setRadius(float newRadius) {
	radius = std::max(0.0f, newRadius);
}

float Light::getRadius() const {
	return radius;
}

void Light::setFalloff(float newFalloff) {
	falloff = std::max(0.01f, newFalloff);
}

float Light::getFalloff() const {
	return falloff;
}

void Light::setConeAngle(float degrees) {
	coneAngle = std::max(0.0f, degrees);
}

float Light::getConeAngle() const {
	return coneAngle;
}

void Light::setConeSoftness(float newSoftness) {
	coneSoftness = std::clamp(newSoftness, 0.0f, 1.0f);
}

float Light::getConeSoftness() const {
	return coneSoftness;
}

void Light::setShadowSoftness(float pixels) {
	shadowSoftness = std::max(0.0f, pixels);
}

float Light::getShadowSoftness() const {
	return shadowSoftness;
}

void Light::setCastShadows(bool newCastShadows) {
	castShadows = newCastShadows;
}

bool Light::getCastShadows() const {
	return castShadows;
}

} /* namespace gl2d */
