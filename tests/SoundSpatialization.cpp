#include "gl2d/AudioEngine.hpp"
#include "gl2d/Sound.hpp"
#include "gl2d/SoundBuffer.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

#include <miniaudio.h>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-58s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static bool near(float a, float b, float eps = 1e-4f) {
	return std::fabs(a - b) < eps;
}

/*
 * Every getter under test reads back the value SoundSource caches, never the ma_sound, so on their
 * own they would keep passing if applySettings stopped pushing spatialization onto a rebuilt
 * ma_sound -- the very regression this test exists for. This probe reaches the protected handle so
 * each scenario can also check what miniaudio will actually mix with.
 */
class SoundProbe : public gl2d::Sound {
public:
	using gl2d::Sound::Sound;

	/* Whether the ma_sound carries exactly the spatialization settings this source reports. */
	bool nativeMatchesSettings() const {
		if (sound == nullptr) {
			return false;
		}
		std::array<float, 3> position = getPosition();
		ma_vec3f nativePosition = ma_sound_get_position(sound);
		ma_positioning expectedPositioning = isRelativeToListener() ? ma_positioning_relative : ma_positioning_absolute;
		return (ma_sound_is_spatialization_enabled(sound) == MA_TRUE) == isSpatializationEnabled()
				&& near(nativePosition.x, position[0]) && near(nativePosition.y, position[1]) && near(nativePosition.z, position[2])
				&& ma_sound_get_positioning(sound) == expectedPositioning
				&& near(ma_sound_get_min_distance(sound), getMinDistance())
				&& ma_sound_get_max_distance(sound) == getMaxDistance()
				&& near(ma_sound_get_rolloff(sound), getAttenuation());
	}
};

int main() {
	gl2d::AudioEngine engine;
	if (!engine.isValid()) {
		std::printf("SKIP: no audio playback device available\n");
		return 77;
	}

	auto wav = std::make_shared<gl2d::SoundBuffer>("assets/test-tone.wav");
	auto ogg = std::make_shared<gl2d::SoundBuffer>("assets/test-tone.ogg");
	if (!wav->isValid() || !ogg->isValid()) {
		std::printf("SKIP: assets/test-tone.wav or .ogg failed to decode\n");
		return 77;
	}

	/* Defaults match miniaudio's own (ma_spatializer_config_init): unspatialized, centered on the
	 * listener, min distance 1, max distance effectively unbounded, unity rolloff. */
	{
		SoundProbe sound(engine, wav);
		check("spatialization is off by default", !sound.isSpatializationEnabled());
		check("...and so is the ma_sound's", sound.nativeMatchesSettings());
		std::array<float, 3> position = sound.getPosition();
		check("position defaults to the origin", near(position[0], 0.0f) && near(position[1], 0.0f) && near(position[2], 0.0f));
		check("not relative to the listener by default", !sound.isRelativeToListener());
		check("min distance defaults to 1", near(sound.getMinDistance(), 1.0f));
		check("max distance defaults to a very large value", sound.getMaxDistance() > 1e6f);
		check("attenuation defaults to 1", near(sound.getAttenuation(), 1.0f));
	}

	/* Every setter round-trips through its getter, on a valid source. */
	{
		SoundProbe sound(engine, wav);
		sound.setSpatializationEnabled(true);
		sound.setPosition(3.0f, -2.0f, 5.0f);
		sound.setRelativeToListener(true);
		sound.setMinDistance(2.5f);
		sound.setMaxDistance(50.0f);
		sound.setAttenuation(0.75f);

		check("setSpatializationEnabled round-trips", sound.isSpatializationEnabled());
		std::array<float, 3> position = sound.getPosition();
		check("setPosition round-trips", near(position[0], 3.0f) && near(position[1], -2.0f) && near(position[2], 5.0f));
		check("setRelativeToListener round-trips", sound.isRelativeToListener());
		check("setMinDistance round-trips", near(sound.getMinDistance(), 2.5f));
		check("setMaxDistance round-trips", near(sound.getMaxDistance(), 50.0f));
		check("setAttenuation round-trips", near(sound.getAttenuation(), 0.75f));
		check("every setter reaches the ma_sound", sound.nativeMatchesSettings());
	}

	/*
	 * setBuffer rebuilds the ma_sound with MA_SOUND_FLAG_NO_SPATIALIZATION (see SoundSource.hpp):
	 * the fresh one comes back unspatialized, at the origin, with miniaudio's stock distance/rolloff
	 * defaults. Spatialization belongs to the source, the same as volume/pitch/looping
	 * (SoundSetBufferKeepsSettings.cpp), and must survive the swap the same way.
	 */
	{
		SoundProbe sound(engine, wav);
		sound.setSpatializationEnabled(true);
		sound.setPosition(10.0f, 20.0f, 0.0f);
		sound.setRelativeToListener(true);
		sound.setMinDistance(4.0f);
		sound.setMaxDistance(200.0f);
		sound.setAttenuation(2.0f);

		sound.setBuffer(ogg);
		check("setBuffer rebuilds a valid sound", sound.isValid());
		check("setBuffer keeps spatialization enabled", sound.isSpatializationEnabled());
		std::array<float, 3> position = sound.getPosition();
		check("setBuffer keeps the position", near(position[0], 10.0f) && near(position[1], 20.0f) && near(position[2], 0.0f));
		check("setBuffer keeps relative-to-listener", sound.isRelativeToListener());
		check("setBuffer keeps the min distance", near(sound.getMinDistance(), 4.0f));
		check("setBuffer keeps the max distance", near(sound.getMaxDistance(), 200.0f));
		check("setBuffer keeps the attenuation", near(sound.getAttenuation(), 2.0f));
		check("setBuffer pushes all of it onto the rebuilt ma_sound", sound.nativeMatchesSettings());
	}

	/* An invalid Sound reads back what it was set to, and hands the settings on once a valid
	 * buffer arrives -- the same contract as volume/pitch/looping. */
	{
		SoundProbe empty(engine, nullptr);
		empty.setSpatializationEnabled(true);
		empty.setPosition(-1.0f, -1.0f, -1.0f);
		check("invalid sound reports spatialization enabled", empty.isSpatializationEnabled());
		std::array<float, 3> position = empty.getPosition();
		check("invalid sound reports the position it was set to", near(position[0], -1.0f) && near(position[1], -1.0f) && near(position[2], -1.0f));

		empty.setBuffer(wav);
		check("setBuffer on an invalid sound makes it valid", empty.isValid());
		check("...and keeps spatialization enabled", empty.isSpatializationEnabled());
		check("...and pushes it onto the new ma_sound", empty.nativeMatchesSettings());
	}

	/* The listener position lives on AudioEngine, independent of any Sound. */
	{
		std::array<float, 3> defaultPosition = engine.getListenerPosition();
		check("listener position defaults to the origin",
				near(defaultPosition[0], 0.0f) && near(defaultPosition[1], 0.0f) && near(defaultPosition[2], 0.0f));

		engine.setListenerPosition(12.0f, -6.0f, 3.0f);
		std::array<float, 3> moved = engine.getListenerPosition();
		check("setListenerPosition round-trips", near(moved[0], 12.0f) && near(moved[1], -6.0f) && near(moved[2], 3.0f));
	}

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
