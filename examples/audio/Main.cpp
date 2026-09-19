#include "gl2d/Gl2d.hpp"
#include "gl2d/Gl2dAudio.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <vector>

/*
 * Exercises engine-audio end to end: a playback-device dropdown built on
 * `AudioEngine::getAvailableDevices()` sitting right on the main screen, four short effects decoded
 * up front through SoundBuffer/Sound (assets/wave_wav.wav, wave_ogg.ogg, wave_mp3.mp3,
 * wave_flac.flac -- one per format the decoding backends cover, built-in WAV/FLAC/MP3 plus the
 * stb_vorbis-backed OGG), and one longer track streamed through Music (assets/Powerful-Trap.mp3),
 * all driven by on-screen buttons rather than key bindings so every control is discoverable without
 * reading the source.
 *
 * gl2d selects a playback device at `AudioEngine` construction rather than through a live device
 * switch (see CLAUDE.md), so picking a new entry from the dropdown does what a real application
 * would have to: tear down every Sound/Music built against the old engine, tear the engine itself
 * down, then rebuild all three against a fresh one for the newly picked device (`openDevice` below)
 * -- decoded SoundBuffers and every on-screen Button survive the swap untouched, since neither
 * depends on a playback device.
 *
 * engine-audio links no renderer of its own (see CLAUDE.md), so this is the one example that links
 * both `engine` (window/shapes/text) and `engine-audio` (AudioEngine/Sound/Music) side by side --
 * exactly the "renderer and sound together" case the two libraries staying independent is meant to
 * support.
 */

namespace {

constexpr float WINDOW_WIDTH = 900.0f;
constexpr float WINDOW_HEIGHT = 560.0f;

const gl2d::Color BUTTON_IDLE(45, 45, 55);
const gl2d::Color BUTTON_HOVER(65, 65, 85);
const gl2d::Color BUTTON_ACTIVE(80, 150, 220);
const gl2d::Color TEXT_DIM(160, 160, 170);
const gl2d::Color TEXT_WARN(230, 120, 90);

/**
 * A clickable rectangle with a centered, multi-line label -- shared by the sound-effect row, the
 * music transport controls and the device dropdown's option list, so all three are hit-tested and
 * drawn the same way.
 */
struct Button {
	gl2d::RectangleShape box;
	gl2d::Text label;

	Button(const std::shared_ptr<gl2d::Font>& font, gl2d::Vec2 position, gl2d::Vec2 size,
			const std::string& text, float textSize = 18.0f) :
			box(size), label(font, text, textSize) {
		box.setPosition(position);
		box.setColor(BUTTON_IDLE);
		label.setOrigin(label.getLocalBounds().getSize() * 0.5f);
		label.setPosition(position + size * 0.5f);
	}

	bool contains(gl2d::Vec2 point) const {
		return box.getGlobalBounds().contains(point);
	}

	void setPosition(gl2d::Vec2 position) {
		box.setPosition(position);
		label.setPosition(position + box.getSize() * 0.5f);
	}

	void setHovered(bool hovered) {
		box.setColor(hovered ? BUTTON_HOVER : BUTTON_IDLE);
	}
};

/**
 * A decoded effect a button replays from the start on every click -- restarting rather than
 * layering overlapping instances keeps one Sound per effect instead of a growing pool.
 *
 * `buffer` and `button` are built once and never touched again; `sound` is the part that depends on
 * which `AudioEngine` is currently open, rebuilt by `openOn` whenever the playback device changes
 * (see `openDevice` in `main`) without re-decoding the file or moving the button.
 */
struct EffectSlot {
	std::shared_ptr<gl2d::SoundBuffer> buffer;
	std::optional<gl2d::Sound> sound;
	Button button;

	EffectSlot(const std::shared_ptr<gl2d::Font>& font, gl2d::Vec2 position, gl2d::Vec2 size,
			const std::string& path, const std::string& label) :
			buffer(std::make_shared<gl2d::SoundBuffer>(path)), button(font, position, size, label) {
	}

	void openOn(gl2d::AudioEngine& engine) {
		sound.emplace(engine, buffer);
	}

	void trigger() {
		sound->stop();
		sound->play();
	}
};

/**
 * Formats a Time as `m:ss`, clamping a negative/undetermined duration to zero instead of printing
 * a sign or letting a division by a just-invalid `Time::Zero` denominator show up elsewhere.
 */
std::string formatTime(gl2d::Time time) {
	int32_t totalSeconds = time.asMilliseconds() / 1000;
	if (totalSeconds < 0) {
		totalSeconds = 0;
	}
	char buffer[16];
	std::snprintf(buffer, sizeof(buffer), "%d:%02d", totalSeconds / 60, totalSeconds % 60);
	return buffer;
}

const char* statusLabel(gl2d::SoundSource::Status status) {
	switch (status) {
	case gl2d::SoundSource::Status::Playing:
		return "Playing";
	case gl2d::SoundSource::Status::Paused:
		return "Paused";
	case gl2d::SoundSource::Status::Stopped:
		return "Stopped";
	}
	return "";
}

/**
 * A closed combo box showing the current selection plus a collapse/expand arrow, and the list of
 * option buttons that appear directly beneath it while open -- built once against a fixed list of
 * option strings, since the set of playback devices doesn't change while the example runs. `index`
 * starts at 0 ("Default (system)", always the first option).
 *
 * The open list shows at most as many rows as fit in the height it is given, and scrolls with the
 * mouse wheel past that -- a machine with several HDMI outputs and virtual sinks lists more devices
 * than the window has room for, and an option drawn below the bottom edge can't be clicked.
 *
 * Drawing is split in two (`drawBox`/`drawOptionsOverlay`) rather than one `draw`: the box belongs
 * in the same draw position as the rest of the top-of-screen UI, but the option list -- which
 * overlaps whatever is laid out beneath the dropdown once open -- must be the *last* thing drawn
 * each frame so it lands on top, gl2d having no depth test to sort it out otherwise.
 */
struct Dropdown {
	static constexpr float OPTION_HEIGHT = 34.0f;
	static constexpr float OPTION_GAP = 2.0f;
	static constexpr float SCROLLBAR_WIDTH = 4.0f;

	gl2d::RectangleShape box;
	gl2d::Text label;
	gl2d::Text arrow;
	std::vector<Button> options;
	std::vector<std::string> labels;
	gl2d::RectangleShape scrollbar;
	std::size_t index = 0;
	std::size_t firstVisible = 0;
	std::size_t visibleCount = 0;
	bool open = false;

	/**
	 * @param iconFont Font the collapse/expand arrow renders with -- `font` (Roboto) has no glyph for
	 * it, the same reason `examples/canvasui` keeps a separate `dejavu-sans.condensed.ttf` alongside
	 * its text font for icon-only symbols.
	 * @param listHeight Height available below the box for the open option list; rows past it scroll.
	 */
	Dropdown(const std::shared_ptr<gl2d::Font>& font, const std::shared_ptr<gl2d::Font>& iconFont, gl2d::Vec2 position,
			gl2d::Vec2 size, float listHeight, const std::vector<std::string>& optionLabels) : box(size),
			label(font, optionLabels[0], 18.0f), arrow(iconFont, "▼", 18.0f), labels(optionLabels) {
		box.setPosition(position);
		box.setColor(BUTTON_IDLE);
		box.setOutlineColor(TEXT_WARN);

		label.setOrigin(gl2d::Vec2(0.0f, label.getLocalBounds().height * 0.5f));
		label.setPosition(position + gl2d::Vec2(16.0f, size.y * 0.5f));

		arrow.setOrigin(gl2d::Vec2(arrow.getLocalBounds().width, arrow.getLocalBounds().height * 0.5f));
		arrow.setPosition(position + gl2d::Vec2(size.x - 16.0f, size.y * 0.5f));

		std::size_t fitting = static_cast<std::size_t>(listHeight / (OPTION_HEIGHT + OPTION_GAP));
		visibleCount = std::clamp<std::size_t>(fitting, 1, optionLabels.size());

		options.reserve(optionLabels.size());
		for (std::size_t i = 0; i < optionLabels.size(); ++i) {
			options.emplace_back(font, position, gl2d::Vec2(size.x, OPTION_HEIGHT), optionLabels[i], 15.0f);
		}
		scrollbar.setColor(TEXT_DIM);
		layoutOptions();
	}

	bool contains(gl2d::Vec2 point) const {
		return box.getGlobalBounds().contains(point);
	}

	bool isOptionVisible(std::size_t i) const {
		return i >= firstVisible && i < firstVisible + visibleCount;
	}

	/** @brief Places the visible window of rows under the box, and sizes the scrollbar to match. */
	void layoutOptions() {
		gl2d::Vec2 listTop = box.getPosition() + gl2d::Vec2(0.0f, box.getSize().y + OPTION_GAP);
		for (std::size_t i = 0; i < options.size(); ++i) {
			float row = static_cast<float>(i) - static_cast<float>(firstVisible);
			options[i].setPosition(listTop + gl2d::Vec2(0.0f, row * (OPTION_HEIGHT + OPTION_GAP)));
		}

		float listHeight = static_cast<float>(visibleCount) * (OPTION_HEIGHT + OPTION_GAP) - OPTION_GAP;
		float total = static_cast<float>(options.size());
		scrollbar.setSize(gl2d::Vec2(SCROLLBAR_WIDTH, listHeight * static_cast<float>(visibleCount) / total));
		scrollbar.setPosition(listTop + gl2d::Vec2(box.getSize().x - SCROLLBAR_WIDTH,
				listHeight * static_cast<float>(firstVisible) / total));
	}

	/**
	 * @brief Scrolls the open list by whole rows.
	 *
	 * @param deltaY Mouse wheel amount; positive (wheel up) scrolls toward the first option.
	 */
	void scroll(float deltaY) {
		if (!open || deltaY == 0.0f) {
			return;
		}
		std::size_t lastFirst = options.size() - visibleCount;
		if (deltaY > 0.0f) {
			firstVisible = (firstVisible > 0) ? firstVisible - 1 : 0;
		} else {
			firstVisible = (firstVisible < lastFirst) ? firstVisible + 1 : lastFirst;
		}
		layoutOptions();
	}

	/**
	 * @brief Handles one left click at `point`: opens the list if closed and `point` hits the box,
	 * or -- if open -- picks whichever option `point` hits (if any) and closes either way, the same
	 * "click outside dismisses without changing the selection" behavior as a native combo box.
	 *
	 * @return `true` if a *different* option than the current one was picked -- the caller's signal
	 * to actually reopen the playback device, rather than tearing everything down for a no-op
	 * reselection of what was already open.
	 */
	bool click(gl2d::Vec2 point) {
		if (open) {
			bool changed = false;
			for (std::size_t i = firstVisible; i < firstVisible + visibleCount; ++i) {
				if (options[i].contains(point)) {
					changed = (i != index);
					index = i;
					label.setString(labels[i]);
					label.setOrigin(gl2d::Vec2(0.0f, label.getLocalBounds().height * 0.5f));
					break;
				}
			}
			open = false;
			arrow.setString("▼");
			return changed;
		}

		if (contains(point)) {
			open = true;
			arrow.setString("▲");
			/* Open scrolled so the current selection is in view. */
			firstVisible = std::min(index, options.size() - visibleCount);
			layoutOptions();
		}
		return false;
	}

	/** @brief Tints the box's outline to flag that the currently open device failed to initialize. */
	void setInvalid(bool invalid) {
		box.setOutlineThickness(invalid ? 2.0f : 0.0f);
	}

	void updateHover(gl2d::Vec2 mouse) {
		box.setColor((!open && contains(mouse)) ? BUTTON_HOVER : BUTTON_IDLE);
		if (open) {
			for (std::size_t i = firstVisible; i < firstVisible + visibleCount; ++i) {
				options[i].setHovered(options[i].contains(mouse));
			}
		}
	}

	void drawBox(gl2d::RenderWindow& window) {
		window.draw(box);
		window.draw(label);
		window.draw(arrow);
	}

	void drawOptionsOverlay(gl2d::RenderWindow& window) {
		if (!open) {
			return;
		}
		for (std::size_t i = firstVisible; i < firstVisible + visibleCount; ++i) {
			window.draw(options[i].box);
			window.draw(options[i].label);
		}
		if (visibleCount < options.size()) {
			window.draw(scrollbar);
		}
	}
};

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d audio", static_cast<int>(WINDOW_WIDTH), static_cast<int>(WINDOW_HEIGHT));
	gl2d::RenderWindow window(windowProps);

	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");
	auto iconFont = std::make_shared<gl2d::Font>("assets/dejavu-sans.condensed.ttf");

	gl2d::Text header(font, "gl2d audio", 32.0f);
	header.setPosition(gl2d::Vec2(30.0f, 16.0f));

	std::vector<std::string> deviceNames = gl2d::AudioEngine::getAvailableDevices();
	std::vector<std::string> deviceOptions;
	deviceOptions.reserve(deviceNames.size() + 1);
	deviceOptions.emplace_back("Default (system)");
	deviceOptions.insert(deviceOptions.end(), deviceNames.begin(), deviceNames.end());

	constexpr gl2d::Vec2 DROPDOWN_SIZE(340.0f, 34.0f);
	constexpr gl2d::Vec2 DROPDOWN_POSITION(30.0f, 56.0f);
	constexpr float DROPDOWN_BOTTOM_MARGIN = 16.0f;
	Dropdown deviceDropdown(font, iconFont, DROPDOWN_POSITION, DROPDOWN_SIZE,
			WINDOW_HEIGHT - (DROPDOWN_POSITION.y + DROPDOWN_SIZE.y) - DROPDOWN_BOTTOM_MARGIN, deviceOptions);

	gl2d::Text effectsLabel(font, "Sound effects (SoundBuffer -> Sound, restarts on every click)", 18.0f);
	effectsLabel.setColor(TEXT_DIM);
	effectsLabel.setPosition(gl2d::Vec2(30.0f, 100.0f));

	constexpr gl2d::Vec2 EFFECT_BUTTON_SIZE(195.0f, 80.0f);
	constexpr float EFFECT_BUTTON_GAP = 15.0f;
	constexpr float EFFECT_ROW_Y = 135.0f;

	auto effectPosition = [](std::size_t index) {
		return gl2d::Vec2(30.0f + static_cast<float>(index) * (EFFECT_BUTTON_SIZE.x + EFFECT_BUTTON_GAP), EFFECT_ROW_Y);
	};

	std::array<EffectSlot, 4> effects { {
		EffectSlot(font, effectPosition(0), EFFECT_BUTTON_SIZE, "assets/wave_wav.wav", "WAV\nwave_wav.wav"),
		EffectSlot(font, effectPosition(1), EFFECT_BUTTON_SIZE, "assets/wave_ogg.ogg", "OGG\nwave_ogg.ogg"),
		EffectSlot(font, effectPosition(2), EFFECT_BUTTON_SIZE, "assets/wave_mp3.mp3", "MP3\nwave_mp3.mp3"),
		EffectSlot(font, effectPosition(3), EFFECT_BUTTON_SIZE, "assets/wave_flac.flac", "FLAC\nwave_flac.flac"),
	} };

	gl2d::Text musicLabel(font, "Music (streamed Music, Powerful-Trap.mp3)", 18.0f);
	musicLabel.setColor(TEXT_DIM);
	musicLabel.setPosition(gl2d::Vec2(30.0f, 245.0f));

	constexpr float TRANSPORT_Y = 280.0f;
	constexpr gl2d::Vec2 TRANSPORT_BUTTON_SIZE(110.0f, 50.0f);
	constexpr float TRANSPORT_GAP = 15.0f;

	Button playButton(font, gl2d::Vec2(30.0f, TRANSPORT_Y), TRANSPORT_BUTTON_SIZE, "Play");
	Button pauseButton(font, gl2d::Vec2(30.0f + (TRANSPORT_BUTTON_SIZE.x + TRANSPORT_GAP), TRANSPORT_Y),
			TRANSPORT_BUTTON_SIZE, "Pause");
	Button stopButton(font, gl2d::Vec2(30.0f + 2.0f * (TRANSPORT_BUTTON_SIZE.x + TRANSPORT_GAP), TRANSPORT_Y),
			TRANSPORT_BUTTON_SIZE, "Stop");
	Button loopButton(font, gl2d::Vec2(30.0f + 3.0f * (TRANSPORT_BUTTON_SIZE.x + TRANSPORT_GAP), TRANSPORT_Y),
			TRANSPORT_BUTTON_SIZE, "Loop: Off");

	constexpr float PROGRESS_Y = 350.0f;
	constexpr gl2d::Vec2 PROGRESS_SIZE(TRANSPORT_BUTTON_SIZE.x * 4.0f + TRANSPORT_GAP * 3.0f, 14.0f);

	gl2d::RectangleShape progressTrack(PROGRESS_SIZE);
	progressTrack.setPosition(gl2d::Vec2(30.0f, PROGRESS_Y));
	progressTrack.setColor(gl2d::Color(35, 35, 42));

	gl2d::RectangleShape progressFill(gl2d::Vec2(0.0f, PROGRESS_SIZE.y));
	progressFill.setPosition(gl2d::Vec2(30.0f, PROGRESS_Y));
	progressFill.setColor(gl2d::Color(80, 150, 220));

	gl2d::Text musicStatus(font, "", 18.0f);
	musicStatus.setPosition(gl2d::Vec2(30.0f, PROGRESS_Y + 26.0f));

	gl2d::Text volumeLabel(font, "", 18.0f);
	volumeLabel.setColor(TEXT_DIM);
	volumeLabel.setPosition(gl2d::Vec2(30.0f, PROGRESS_Y + 70.0f));

	gl2d::Text hint(font, "Up/Down: master volume      Escape: quit", 16.0f);
	hint.setColor(TEXT_DIM);
	hint.setPosition(gl2d::Vec2(30.0f, WINDOW_HEIGHT - 36.0f));

	float masterVolume = 1.0f;

	std::optional<gl2d::AudioEngine> engine;
	std::optional<gl2d::Music> music;

	/*
	 * Tears down every Sound/Music built against the current engine (order matters: dependents
	 * before the engine they were built from), opens a fresh AudioEngine for deviceName, then
	 * rebuilds them against it. SoundBuffers and Buttons are untouched -- neither depends on a
	 * playback device.
	 */
	auto openDevice = [&](const std::string& deviceName) {
		for (EffectSlot& effect : effects) {
			effect.sound.reset();
		}
		music.reset();
		engine.reset();

		engine.emplace(deviceName);
		engine->setVolume(masterVolume);
		deviceDropdown.setInvalid(!engine->isValid());

		for (EffectSlot& effect : effects) {
			effect.openOn(*engine);
		}
		music.emplace(*engine, "assets/Powerful-Trap.mp3");
	};

	openDevice(std::string()); /* "Default (system)", matching the dropdown's initial selection. */

	while (!window.shouldClose()) {
		gl2d::Vec2 mouse = gl2d::Mouse::getPosition(window);

		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::Up) {
					masterVolume = (masterVolume + 0.05f > 1.0f) ? 1.0f : masterVolume + 0.05f;
					engine->setVolume(masterVolume);
				} else if (key->code == gl2d::Keyboard::Key::Down) {
					masterVolume = (masterVolume - 0.05f < 0.0f) ? 0.0f : masterVolume - 0.05f;
					engine->setVolume(masterVolume);
				}
			} else if (const auto* wheel = event->getIf<gl2d::Event::MouseWheelScrolled>()) {
				deviceDropdown.scroll(wheel->deltaY);
			} else if (const auto* pressed = event->getIf<gl2d::Event::MouseButtonPressed>()) {
				if (pressed->button == gl2d::Mouse::Button::Left) {
					/* The dropdown claims the click on its own if it's open or being opened -- its
					 * option list can overlap the effect buttons below once expanded, and a click
					 * meant for an option must not also register on whatever it's covering. */
					if (deviceDropdown.open || deviceDropdown.contains(mouse)) {
						if (deviceDropdown.click(mouse)) {
							std::size_t picked = deviceDropdown.index;
							openDevice((picked == 0) ? std::string() : deviceNames[picked - 1]);
						}
					} else {
						for (EffectSlot& effect : effects) {
							if (effect.button.contains(mouse)) {
								effect.trigger();
							}
						}
						if (playButton.contains(mouse)) {
							music->play();
						} else if (pauseButton.contains(mouse)) {
							music->pause();
						} else if (stopButton.contains(mouse)) {
							music->stop();
						} else if (loopButton.contains(mouse)) {
							music->setLooping(!music->isLooping());
						}
					}
				}
			}
		}

		deviceDropdown.updateHover(mouse);
		for (EffectSlot& effect : effects) {
			effect.button.setHovered(effect.button.contains(mouse));
		}
		playButton.setHovered(playButton.contains(mouse));
		pauseButton.setHovered(pauseButton.contains(mouse));
		stopButton.setHovered(stopButton.contains(mouse));
		loopButton.setHovered(loopButton.contains(mouse));
		loopButton.box.setColor(music->isLooping() ? BUTTON_ACTIVE : (loopButton.contains(mouse) ? BUTTON_HOVER : BUTTON_IDLE));
		loopButton.label.setString(music->isLooping() ? "Loop: On" : "Loop: Off");
		loopButton.label.setOrigin(loopButton.label.getLocalBounds().getSize() * 0.5f);

		gl2d::Time duration = music->getDuration();
		gl2d::Time offset = music->getPlayingOffset();
		float progressRatio = (duration > gl2d::Time::Zero) ? (offset.asSeconds() / duration.asSeconds()) : 0.0f;
		if (progressRatio > 1.0f) {
			progressRatio = 1.0f;
		}
		progressFill.setSize(gl2d::Vec2(PROGRESS_SIZE.x * progressRatio, PROGRESS_SIZE.y));

		char statusBuffer[64];
		std::snprintf(statusBuffer, sizeof(statusBuffer), "%s -- %s / %s", statusLabel(music->getStatus()),
				formatTime(offset).c_str(), formatTime(duration).c_str());
		musicStatus.setString(statusBuffer);

		char volumeBuffer[48];
		std::snprintf(volumeBuffer, sizeof(volumeBuffer), "Master volume: %d%%", static_cast<int>(masterVolume * 100.0f + 0.5f));
		volumeLabel.setString(volumeBuffer);

		window.clear(gl2d::Color(18, 18, 24));

		window.draw(header);
		deviceDropdown.drawBox(window);

		window.draw(effectsLabel);
		for (EffectSlot& effect : effects) {
			window.draw(effect.button.box);
			window.draw(effect.button.label);
		}

		window.draw(musicLabel);
		window.draw(playButton.box);
		window.draw(playButton.label);
		window.draw(pauseButton.box);
		window.draw(pauseButton.label);
		window.draw(stopButton.box);
		window.draw(stopButton.label);
		window.draw(loopButton.box);
		window.draw(loopButton.label);

		window.draw(progressTrack);
		window.draw(progressFill);
		window.draw(musicStatus);
		window.draw(volumeLabel);

		window.draw(hint);

		deviceDropdown.drawOptionsOverlay(window);

		window.display();
	}

	return 0;
}
