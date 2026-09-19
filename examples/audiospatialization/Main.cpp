#include "gl2d/Gl2d.hpp"
#include "gl2d/Gl2dAudio.hpp"

#include <cmath>
#include <cstdio>
#include <memory>
#include <optional>

/*
 * Demonstrates gl2d::SoundSource's positional audio (setSpatializationEnabled/setPosition/
 * setMinDistance/setMaxDistance/setAttenuation) against gl2d::AudioEngine::setListenerPosition.
 *
 * The listener (cyan ring) sits still at the center of the window; a looping tone (the orange
 * circle) follows the mouse. Screen pixels are mapped to the audio engine's world units through
 * PIXELS_PER_UNIT, and minDistance/maxDistance/attenuation below are tuned against that scale so
 * the falloff is clearly audible without the tone vanishing near the middle of the window or
 * staying at full volume all the way to the edges -- gl2d has no concept of "screen units" for
 * audio, this mapping is entirely this example's choice.
 *
 * Space toggles spatialization on and off for an A/B comparison: off, the tone plays dry, at a
 * constant volume, wherever the mouse is (miniaudio still mixes it centered on both output
 * channels since it's a mono source, but panning and distance attenuation both stop applying).
 */

int main() {
	gl2d::WindowProps windowProps("gl2d audio spatialization", 900, 600);
	gl2d::RenderWindow window(windowProps);

	gl2d::Vec2 windowSize(static_cast<float>(window.getWidth()), static_cast<float>(window.getHeight()));
	gl2d::Vec2 center = windowSize * 0.5f;

	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");

	gl2d::Text header(font, "Audio spatialization", 30.0f);
	header.setPosition(gl2d::Vec2(30.0f, 16.0f));

	gl2d::Text hint(font, "Move the mouse: pan/attenuate the tone around the listener      Space: toggle spatialization      Escape: quit", 16.0f);
	hint.setColor(gl2d::Color(160, 160, 170));
	hint.setPosition(gl2d::Vec2(30.0f, windowSize.y - 34.0f));

	gl2d::Text status(font, "", 18.0f);
	status.setPosition(gl2d::Vec2(30.0f, 60.0f));

	constexpr float LISTENER_RADIUS = 14.0f;
	gl2d::CircleShape listenerIcon(LISTENER_RADIUS);
	listenerIcon.setOrigin(gl2d::Vec2(LISTENER_RADIUS, LISTENER_RADIUS));
	listenerIcon.setPosition(center);
	listenerIcon.setColor(gl2d::Color(30, 30, 36));
	listenerIcon.setOutlineColor(gl2d::Color(80, 220, 255));
	listenerIcon.setOutlineThickness(3.0f);

	constexpr float SOURCE_RADIUS = 10.0f;
	gl2d::CircleShape sourceIcon(SOURCE_RADIUS);
	sourceIcon.setOrigin(gl2d::Vec2(SOURCE_RADIUS, SOURCE_RADIUS));
	sourceIcon.setColor(gl2d::Color(230, 140, 60));

	gl2d::AudioEngine engine;
	if (!engine.isValid()) {
		std::printf("No audio playback device available -- running with visuals only, no sound.\n");
	}
	/* The listener stays at the world origin for the whole example; set once, explicitly, rather
	 * than relying on AudioEngine's default (also the origin) to make the mapping below obvious. */
	engine.setListenerPosition(0.0f, 0.0f);

	auto buffer = std::make_shared<gl2d::SoundBuffer>("assets/test-tone.wav");
	gl2d::Sound tone(engine, buffer);
	tone.setLooping(true);
	tone.setSpatializationEnabled(true);
	/* Tuned against PIXELS_PER_UNIT below: full volume within ~80px of the listener, then an inverse
	 * falloff that bottoms out at ~420px (maxDistance) at roughly 14% gain -- quiet but never
	 * silent, so the tone stays audible out to the corners of the window. */
	tone.setMinDistance(0.67f);
	tone.setMaxDistance(3.5f);
	tone.setAttenuation(1.5f);
	tone.play();

	constexpr float PIXELS_PER_UNIT = 120.0f;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::Space) {
					tone.setSpatializationEnabled(!tone.isSpatializationEnabled());
				}
			}
		}

		gl2d::Vec2 mouse = gl2d::Mouse::getPosition(window);
		gl2d::Vec2 offset = mouse - center;
		/* gl2d's Y grows downward on screen; audio's Y is just another spatial axis, so no flip is
		 * needed here -- "below the listener" and "above" only need to be consistent, not match any
		 * particular up/down convention. */
		float worldX = offset.x / PIXELS_PER_UNIT;
		float worldY = offset.y / PIXELS_PER_UNIT;
		tone.setPosition(worldX, worldY);
		sourceIcon.setPosition(mouse);

		float distance = std::sqrt(worldX * worldX + worldY * worldY);
		char statusBuffer[128];
		std::snprintf(statusBuffer, sizeof(statusBuffer), "Spatialization: %s      distance from listener: %.2f units      %s",
				tone.isSpatializationEnabled() ? "ON" : "off", distance,
				engine.isValid() ? "" : "(no playback device)");
		status.setString(statusBuffer);

		window.clear(gl2d::Color(18, 18, 24));
		window.draw(header);
		window.draw(status);
		window.draw(listenerIcon);
		window.draw(sourceIcon);
		window.draw(hint);
		window.display();
	}

	return 0;
}
