#ifndef ANIMATEDSPRITE_HPP_
#define ANIMATEDSPRITE_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Sprite.hpp"
#include "gl2d/SpriteSheet.hpp"
#include "gl2d/Time.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace gl2d {

/**
 * @brief A `Sprite` that flips through a `SpriteSheet`'s frames over time.
 *
 * Owns no timer of its own: the caller drives playback by passing each frame's delta time to
 * `update`, the same way `Transformable`'s callers own their own render loop rather than gl2d
 * polling a clock internally (see `Clock`/`Time`). By default the whole sheet's grid frames play in
 * order (index 0, 1, 2, ...); `setFrames` picks a specific subsequence/order instead (e.g. only the
 * "walk" rows of a larger sheet, or a non-monotonic sequence for a hand-authored effect), and
 * `setRegionFrames` plays a sequence of the sheet's named regions instead of grid indices, for a
 * portion of a sheet that isn't uniformly gridded (see `SpriteSheet::setRegion`). The two frame
 * sources are mutually exclusive: setting one clears the other.
 */
class GL2D_API AnimatedSprite : public Sprite {
public:
	/**
	 * @brief Builds an animated sprite with no sprite sheet set.
	 */
	AnimatedSprite();

	/**
	 * @brief Builds an animated sprite that plays every frame of a sheet in order.
	 *
	 * @param sheet Sprite sheet to animate; an empty pointer leaves the sprite blank, like the
	 * default constructor.
	 */
	explicit AnimatedSprite(const std::shared_ptr<SpriteSheet>& sheet);

	/**
	 * @brief Sets the sprite sheet to animate, resetting playback to its first frame.
	 *
	 * Also sets the underlying `Sprite`'s texture to the sheet's, and clears any frame subsequence
	 * set by `setFrames`/`setRegionFrames` -- call the relevant one again afterwards if a subsequence
	 * is still wanted. Playback resumes as if `play` had been called, so a sheet set after a
	 * non-looping animation ended plays instead of staying frozen on its last frame.
	 *
	 * @param newSheet New sprite sheet; an empty pointer clears the sprite, like `Sprite::setTexture`.
	 */
	void setSpriteSheet(const std::shared_ptr<SpriteSheet>& newSheet);

	/**
	 * @brief Gets the current sprite sheet.
	 *
	 * @return The sheet set by `setSpriteSheet`/the constructor, or an empty pointer if none.
	 */
	const std::shared_ptr<SpriteSheet>& getSpriteSheet() const;

	/**
	 * @brief Restricts playback to a specific subsequence of the sheet's grid frames, in the given
	 * order.
	 *
	 * Resets playback to the first entry of the new sequence and resumes it (as if `play` had been
	 * called), and clears any region sequence set by `setRegionFrames`. Pass an empty vector to go
	 * back to playing every grid frame of the sheet in order (the default). An index the sheet has
	 * no grid frame for (i.e. `>= SpriteSheet::getFrameCount()`) leaves the previously displayed
	 * texture rectangle in place when its turn comes up, like an unknown name in `setRegionFrames`.
	 *
	 * @param frameIndices Grid frame indices (see `SpriteSheet::getFrameRect`) to play, in order.
	 */
	void setFrames(std::vector<std::size_t> frameIndices);

	/**
	 * @brief Gets the current grid frame subsequence.
	 *
	 * @return The sequence set by `setFrames`, or empty if playing every grid frame in order, or if a
	 * region sequence is set instead (see `getRegionFrames`).
	 */
	const std::vector<std::size_t>& getFrames() const;

	/**
	 * @brief Restricts playback to a sequence of the sheet's named regions, in the given order.
	 *
	 * For the part of a sheet that isn't a uniform grid -- e.g. a run cycle whose last few frames are
	 * a non-uniformly-sized fall-to-the-ground sequence a fixed-size grid can't address (see
	 * `SpriteSheet::setRegion`). Resets playback to the first entry and resumes it (as if `play` had
	 * been called), and clears any grid frame subsequence set by `setFrames`. A name with no matching
	 * region (see `SpriteSheet::getRegion`) leaves the previously displayed texture rectangle in
	 * place when its turn comes up in `update`.
	 *
	 * @param regionNames Region names to play, in order.
	 */
	void setRegionFrames(std::vector<std::string> regionNames);

	/**
	 * @brief Gets the current named-region frame sequence.
	 *
	 * @return The sequence set by `setRegionFrames`, or empty if playing grid frames instead.
	 */
	const std::vector<std::string>& getRegionFrames() const;

	/**
	 * @brief Sets how long each frame is displayed for.
	 *
	 * @param newFrameTime Per-frame display duration; `Time::Zero` or negative pauses auto-advance in
	 * `update` (the current frame stays displayed until changed another way).
	 */
	void setFrameTime(Time newFrameTime);

	/**
	 * @brief Gets how long each frame is displayed for.
	 *
	 * @return The duration set by `setFrameTime`.
	 */
	Time getFrameTime() const;

	/**
	 * @brief Sets whether playback restarts from the first frame after the last one.
	 *
	 * @param newLooping `true` to loop (the default), `false` to stop and hold on the last frame.
	 */
	void setLooping(bool newLooping);

	/**
	 * @brief Tells whether playback loops.
	 *
	 * @return `true` if looping.
	 */
	bool isLooping() const;

	/**
	 * @brief Resumes advancing frames in `update`.
	 */
	void play();

	/**
	 * @brief Stops advancing frames in `update`, holding on the current frame.
	 */
	void pause();

	/**
	 * @brief Pauses and rewinds playback to the first frame.
	 */
	void stop();

	/**
	 * @brief Tells whether `update` is currently advancing frames.
	 *
	 * `false` after `pause`/`stop`, or after a non-looping animation reaches its last frame. Setting
	 * a new sheet or frame sequence resumes it (see `setSpriteSheet`/`setFrames`).
	 *
	 * @return `true` if playing.
	 */
	bool isPlaying() const;

	/**
	 * @brief Jumps directly to a frame of the current sequence, without waiting for `update`.
	 *
	 * Restarts the frame's display duration, so the frame jumped to is shown for a full
	 * `getFrameTime()` whatever had already elapsed on the previous one. Does not resume playback if
	 * it was paused or had ended.
	 *
	 * @param frameIndex Index into the current sequence (see `getFrames`/`getRegionFrames`), clamped
	 * to the last valid index if out of range.
	 */
	void setCurrentFrame(std::size_t frameIndex);

	/**
	 * @brief Gets the current position in the sequence.
	 *
	 * @return Index into the current sequence (see `getFrames`/`getRegionFrames`), not a
	 * `SpriteSheet` grid index or region name directly unless no subsequence was set.
	 */
	std::size_t getCurrentFrame() const;

	/**
	 * @brief Advances playback by an elapsed time, updating the displayed texture rectangle.
	 *
	 * A no-op while paused/stopped, with no sprite sheet set, or with an empty sequence. The texture
	 * rectangle is only re-applied when the frame actually changes, so one the caller set itself in
	 * between (e.g. a horizontal flip via a negative width) survives until the next frame.
	 *
	 * @param deltaTime Time elapsed since the last `update` call.
	 */
	void update(Time deltaTime);

private:
	std::size_t getSequenceLength() const;
	void applyCurrentFrame();

	std::shared_ptr<SpriteSheet> spriteSheet;
	std::vector<std::size_t> frameIndices;
	std::vector<std::string> regionFrames;
	Time frameTime;
	Time elapsedInFrame;
	std::size_t currentFrame;
	bool looping;
	bool playing;
};

} /* namespace gl2d */

#endif /* ANIMATEDSPRITE_HPP_ */
