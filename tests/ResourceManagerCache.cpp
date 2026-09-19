#include "gl2d/SoundBuffer.hpp"
#include "gl2d/audio/ResourceManager.hpp"
#include <cstdio>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	/* No AudioEngine/playback device needed -- SoundBuffer decoding is independent of the device,
	 * and ResourceManager itself is a plain std::unordered_map<std::string, shared_ptr<T>> wrapper
	 * with no GL/audio calls of its own. Never skips. The engine-side copy
	 * (gl2d::ResourceManager<Texture2D>, <Font>, ...) is the same code under another name, only
	 * exercised here through this one. */

	gl2d::audio::ResourceManager<gl2d::SoundBuffer> manager;
	check("empty cache reports size 0", manager.size() == 0);
	check("empty cache doesn't contain an unloaded path", !manager.contains("assets/test-tone.wav"));

	auto first = manager.load("assets/test-tone.wav");
	check("a valid path loads successfully", first != nullptr);
	check("the loaded buffer decoded correctly", first && first->isValid());
	check("the cache now contains the path", manager.contains("assets/test-tone.wav"));
	check("the cache now reports size 1", manager.size() == 1);

	auto second = manager.load("assets/test-tone.wav");
	check("a second load of the same path returns the same instance",
			first.get() == second.get());
	check("no new entry was cached for the repeated load", manager.size() == 1);

	auto other = manager.load("assets/test-tone-48k.wav");
	check("a different path loads a different instance", other != nullptr && other.get() != first.get());
	check("the cache now reports size 2", manager.size() == 2);

	auto missing = manager.load("assets/does-not-exist.wav");
	check("a failed load returns nullptr", missing == nullptr);
	check("a failed load isn't cached", !manager.contains("assets/does-not-exist.wav"));
	check("cache size is unaffected by a failed load", manager.size() == 2);

	std::shared_ptr<gl2d::SoundBuffer> keepAlive = first;
	check("release removes the path from the cache", manager.release("assets/test-tone.wav"));
	check("the path is no longer reported as cached", !manager.contains("assets/test-tone.wav"));
	check("releasing an already-removed path returns false", !manager.release("assets/test-tone.wav"));
	check("a shared_ptr held elsewhere keeps the resource alive past release",
			keepAlive->isValid());
	check("a fresh load after release is a new instance, not the released one",
			manager.load("assets/test-tone.wav").get() != keepAlive.get());

	manager.clear();
	check("clear empties the cache", manager.size() == 0);
	check("clear removes every path, not just the last one loaded",
			!manager.contains("assets/test-tone-48k.wav"));

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
