#include "gl2d/Gl2d.hpp"
#include <cstdio>
#include <string>

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-74s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

using Key = gl2d::Keyboard::Key;
using Scancode = gl2d::Keyboard::Scancode;

static constexpr int FIRST = static_cast<int>(Scancode::A);
static constexpr int LAST = static_cast<int>(Scancode::Pause);

static bool isLayoutDependent(Scancode scancode) {
	return (scancode >= Scancode::A && scancode <= Scancode::Z)
			|| (scancode >= Scancode::LBracket && scancode <= Scancode::Hyphen);
}

int main() {
	/* Before any window exists, GLFW is not initialized and there is no layout to ask: both
	 * conversions must fall back to the same-named value rather than call into GLFW. */
	bool identityWithoutGlfw = true;
	for (int i = FIRST; i <= LAST; ++i) {
		identityWithoutGlfw = identityWithoutGlfw
				&& gl2d::Keyboard::localize(static_cast<Scancode>(i)) == static_cast<Key>(i)
				&& gl2d::Keyboard::delocalize(static_cast<Key>(i)) == static_cast<Scancode>(i);
	}
	check("without GLFW, localize/delocalize are the identity", identityWithoutGlfw);

	gl2d::RenderWindow window(gl2d::WindowProps("KeyboardLayout", 100, 100));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no window available\n");
		return 77;
	}

	/* Whatever the active layout: every key that does not depend on it (digit row, function keys,
	 * arrows, modifiers, numpad...) has the same value in both enumerations. */
	bool fixedKeysUnchanged = true;
	for (int i = FIRST; i <= LAST; ++i) {
		Scancode scancode = static_cast<Scancode>(i);
		if (!isLayoutDependent(scancode)) {
			fixedKeysUnchanged = fixedKeysUnchanged && gl2d::Keyboard::localize(scancode) == static_cast<Key>(i)
					&& gl2d::Keyboard::delocalize(static_cast<Key>(i)) == scancode;
		}
	}
	check("layout-independent keys (digits included) are the same in both enums", fixedKeysUnchanged);

	/* The two conversions are inverses of each other, and no two physical keys claim the same Key. */
	bool roundTripFromScancode = true;
	bool injective = true;
	for (int i = FIRST; i <= LAST; ++i) {
		Key key = gl2d::Keyboard::localize(static_cast<Scancode>(i));
		if (key == Key::Unknown) {
			continue;
		}
		roundTripFromScancode = roundTripFromScancode && gl2d::Keyboard::delocalize(key) == static_cast<Scancode>(i);
		for (int j = i + 1; j <= LAST; ++j) {
			injective = injective && gl2d::Keyboard::localize(static_cast<Scancode>(j)) != key;
		}
	}
	check("delocalize(localize(s)) == s for every key localize names", roundTripFromScancode);
	check("no two physical keys localize to the same Key", injective);

	bool roundTripFromKey = true;
	for (int i = FIRST; i <= LAST; ++i) {
		Scancode scancode = gl2d::Keyboard::delocalize(static_cast<Key>(i));
		if (scancode != Scancode::Unknown) {
			roundTripFromKey = roundTripFromKey && gl2d::Keyboard::localize(scancode) == static_cast<Key>(i);
		}
	}
	check("localize(delocalize(k)) == k for every key the layout has", roundTripFromKey);

	/* Every letter stays reachable on any layout: typed by some key on a Latin layout, or through
	 * the physical fallback on a non-Latin one (whose keys type multi-byte characters). */
	bool allLettersReachable = true;
	for (int i = static_cast<int>(Key::A); i <= static_cast<int>(Key::Z); ++i) {
		allLettersReachable = allLettersReachable && gl2d::Keyboard::delocalize(static_cast<Key>(i)) != Scancode::Unknown;
	}
	check("all 26 letter keys have a position in the active layout", allLettersReachable);

	check("getDescription(Escape) == \"Escape\"", gl2d::Keyboard::getDescription(Scancode::Escape) == "Escape");
	check("getDescription(Num1) == \"1\" (the digit row keeps its digit)",
			gl2d::Keyboard::getDescription(Scancode::Num1) == "1");
	check("getDescription(Unknown) == \"Unknown\"", gl2d::Keyboard::getDescription(Scancode::Unknown) == "Unknown");

	/* Layout-specific expectations, for the two layouts this can be checked against without
	 * changing the user's input settings: whichever one is active. */
	std::string upperLeft = gl2d::Keyboard::getDescription(Scancode::Q)
			+ gl2d::Keyboard::getDescription(Scancode::W) + gl2d::Keyboard::getDescription(Scancode::Y);
	std::printf("\n  active layout reads \"%s\" at the US \"QWY\" positions\n", upperLeft.c_str());

	if (upperLeft == "AZY") {
		std::printf("  AZERTY detected:\n");
		check("the key labelled Z is Key::Z, at Scancode::W", gl2d::Keyboard::localize(Scancode::W) == Key::Z
				&& gl2d::Keyboard::delocalize(Key::Z) == Scancode::W);
		check("the key labelled A is Key::A, at Scancode::Q", gl2d::Keyboard::localize(Scancode::Q) == Key::A
				&& gl2d::Keyboard::delocalize(Key::A) == Scancode::Q);
		check("the key labelled M is Key::M, at Scancode::Semicolon",
				gl2d::Keyboard::localize(Scancode::Semicolon) == Key::M);
		check("the key at the US M position types ',' -> Key::Comma",
				gl2d::Keyboard::localize(Scancode::M) == Key::Comma);
		check("Key::LBracket (no unshifted '[' on AZERTY) falls back to its position",
				gl2d::Keyboard::delocalize(Key::LBracket) == Scancode::LBracket);
		check("getDescription(Scancode::W) reads \"Z\"", gl2d::Keyboard::getDescription(Scancode::W) == "Z");
	} else if (upperLeft == "QWY") {
		std::printf("  US QWERTY detected:\n");
		bool identity = true;
		for (int i = FIRST; i <= LAST; ++i) {
			identity = identity && gl2d::Keyboard::localize(static_cast<Scancode>(i)) == static_cast<Key>(i);
		}
		check("every key localizes to its own name", identity);
	} else {
		std::printf("  neither AZERTY nor US QWERTY: layout-specific checks skipped\n");
	}

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
