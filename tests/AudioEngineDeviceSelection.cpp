#include "gl2d/AudioEngine.hpp"
#include <algorithm>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-64s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	gl2d::AudioEngine defaultEngine;
	if (!defaultEngine.isValid()) {
		std::printf("SKIP: no audio playback device available\n");
		return 77;
	}

	std::vector<std::string> devices = gl2d::AudioEngine::getAvailableDevices();
	check("getAvailableDevices() is non-empty when a device is reachable", !devices.empty());
	check("getAvailableDevices() names are unique",
			std::set<std::string>(devices.begin(), devices.end()).size() == devices.size());

	/* getDevice() answers from the enumeration (matching the default device through the backend's
	 * isDefault flag), not from the device's own name -- which a backend unable to query the
	 * default device reports as "Default Playback Device", a name no enumerated entry carries. */
	std::string defaultName = defaultEngine.getDevice();
	check("getDevice() on a default-constructed engine returns a non-empty name", !defaultName.empty());
	check("the default engine's device is among the enumerated devices",
			std::find(devices.begin(), devices.end(), defaultName) != devices.end());

	/* The round trip the whole feature exists for, on every device rather than just the default:
	 * opening by name must land on that device and report the same name back. An empty name would
	 * pass vacuously (it opens the default, and "" == ""), hence the explicit non-empty check. With
	 * duplicate names disambiguated, this is also what catches "second of two identical headsets
	 * opens the first". A device held exclusively by another process falls back to the default
	 * and fails here -- that is a real mismatch, not a flake to paper over. */
	for (const std::string& name : devices) {
		gl2d::AudioEngine named(name);
		std::string reported = named.getDevice();
		std::printf("  device \"%s\" -> \"%s\"\n", name.c_str(), reported.c_str());
		check("  enumerated name is non-empty", !name.empty());
		check("  opening the device by name is valid", named.isValid());
		check("  opened engine reports the same device name", reported == name);
	}

	/* An unknown name is a fallback to the default device (logged), not a failure: matches the
	 * constructor's documented contract. */
	gl2d::AudioEngine fallback("this device does not exist, presumably");
	check("an unknown device name falls back to the default rather than failing", fallback.isValid());
	check("the fallback engine reports the default device", fallback.getDevice() == defaultName);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
