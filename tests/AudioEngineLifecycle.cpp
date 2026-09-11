#include "gl2d/AudioEngine.hpp"
#include <cstdio>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	gl2d::AudioEngine first;

	/* No playback device reachable (headless CI, no PulseAudio/ALSA/PipeWire server) -- the
	 * audio-side equivalent of "no OpenGL context". 77 is CTest's conventional "skipped" code. */
	if (!first.isValid()) {
		std::printf("SKIP: no audio playback device available\n");
		return 77;
	}

	/* Unlike RenderWindow, AudioEngine has no ref-counted shared init/shutdown to leak across
	 * instances (ma_engine_init/ma_engine_uninit are fully self-contained per instance), so two
	 * independent engines, and a nested one, must both work with no interference. */
	{
		gl2d::AudioEngine nested;
		check("a nested engine also initializes", nested.isValid());
	}
	check("the outer engine is unaffected by the nested one's destruction", first.isValid());

	gl2d::AudioEngine second;
	check("a second, sequential engine also initializes", second.isValid());

	first.setVolume(0.25f);
	check("setVolume/getVolume round-trip", first.getVolume() == 0.25f);
	check("the second engine's volume is independent (default 1.0, unaffected by first's setVolume)",
			second.getVolume() == 1.0f);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
