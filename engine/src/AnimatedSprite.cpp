#include "gl2d/AnimatedSprite.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace gl2d {

AnimatedSprite::AnimatedSprite() :
		frameTime(Time::seconds(0.1f)), currentFrame(0), looping(true), playing(true) {
}

AnimatedSprite::AnimatedSprite(const std::shared_ptr<SpriteSheet>& sheet) : AnimatedSprite() {
	setSpriteSheet(sheet);
}

void AnimatedSprite::setSpriteSheet(const std::shared_ptr<SpriteSheet>& newSheet) {
	spriteSheet = newSheet;
	setTexture(spriteSheet ? spriteSheet->getTexture() : nullptr);
	frameIndices.clear();
	regionFrames.clear();
	currentFrame = 0;
	elapsedInFrame = Time::Zero;
	/* `playing` doubles as the end-of-animation marker `update` clears on the last frame of a
	 * non-looping sequence, so a reset leaving it false would silently freeze the new sequence --
	 * the same reason `setFrames`/`setRegionFrames` resume too. */
	playing = true;
	applyCurrentFrame();
}

const std::shared_ptr<SpriteSheet>& AnimatedSprite::getSpriteSheet() const {
	return spriteSheet;
}

void AnimatedSprite::setFrames(std::vector<std::size_t> newFrameIndices) {
	frameIndices = std::move(newFrameIndices);
	regionFrames.clear();
	currentFrame = 0;
	elapsedInFrame = Time::Zero;
	playing = true;
	applyCurrentFrame();
}

const std::vector<std::size_t>& AnimatedSprite::getFrames() const {
	return frameIndices;
}

void AnimatedSprite::setRegionFrames(std::vector<std::string> newRegionFrames) {
	regionFrames = std::move(newRegionFrames);
	frameIndices.clear();
	currentFrame = 0;
	elapsedInFrame = Time::Zero;
	playing = true;
	applyCurrentFrame();
}

const std::vector<std::string>& AnimatedSprite::getRegionFrames() const {
	return regionFrames;
}

void AnimatedSprite::setFrameTime(Time newFrameTime) {
	frameTime = newFrameTime;
}

Time AnimatedSprite::getFrameTime() const {
	return frameTime;
}

void AnimatedSprite::setLooping(bool newLooping) {
	looping = newLooping;
}

bool AnimatedSprite::isLooping() const {
	return looping;
}

void AnimatedSprite::play() {
	playing = true;
}

void AnimatedSprite::pause() {
	playing = false;
}

void AnimatedSprite::stop() {
	playing = false;
	currentFrame = 0;
	elapsedInFrame = Time::Zero;
	applyCurrentFrame();
}

bool AnimatedSprite::isPlaying() const {
	return playing;
}

void AnimatedSprite::setCurrentFrame(std::size_t frameIndex) {
	std::size_t sequenceLength = getSequenceLength();
	if (sequenceLength == 0) {
		return;
	}

	currentFrame = std::min(frameIndex, sequenceLength - 1);
	elapsedInFrame = Time::Zero;
	applyCurrentFrame();
}

std::size_t AnimatedSprite::getCurrentFrame() const {
	return currentFrame;
}

void AnimatedSprite::update(Time deltaTime) {
	std::size_t sequenceLength = getSequenceLength();
	if (!playing || sequenceLength == 0 || frameTime <= Time::Zero) {
		return;
	}

	std::size_t previousFrame = currentFrame;

	elapsedInFrame += deltaTime;

	/* How many whole frames the elapsed time covers, computed rather than stepped one frame at a
	 * time: a `deltaTime` of several seconds against a short `frameTime` -- a breakpoint, a stalled
	 * frame, a window dragged around -- would otherwise spin tens of thousands of iterations to land
	 * on the state a division reaches directly. */
	int64_t frameMicroseconds = frameTime.asMicroseconds();
	int64_t framesAdvanced = elapsedInFrame.asMicroseconds() / frameMicroseconds;
	if (framesAdvanced <= 0) {
		return;
	}

	elapsedInFrame -= Time::microseconds(framesAdvanced * frameMicroseconds);

	if (looping) {
		/* Reduced before the addition rather than after: `framesAdvanced` is unbounded, while
		 * `currentFrame` plus a wrapped count cannot overflow. */
		int64_t length = static_cast<int64_t>(sequenceLength);
		int64_t wrapped = framesAdvanced % length;
		currentFrame = static_cast<std::size_t>((static_cast<int64_t>(currentFrame) + wrapped) % length);
		/* Strictly greater: landing exactly on the last frame is not the end of the animation, it is
		 * the last frame being displayed for its own frameTime. Playback stops only once the elapsed
		 * time would carry it past that. */
	} else if (framesAdvanced > static_cast<int64_t>(sequenceLength - 1 - currentFrame)) {
		currentFrame = sequenceLength - 1;
		playing = false;
		elapsedInFrame = Time::Zero;
	} else {
		currentFrame += static_cast<std::size_t>(framesAdvanced);
	}

	/* Only on an actual frame change: a texture rectangle the caller set itself -- e.g. the
	 * negative width `Sprite::setTextureRect` documents as the way to flip a sprite horizontally --
	 * must survive the ticks in between rather than being reverted on every update. */
	if (currentFrame != previousFrame) {
		applyCurrentFrame();
	}
}

std::size_t AnimatedSprite::getSequenceLength() const {
	if (!spriteSheet) {
		return 0;
	}

	if (!regionFrames.empty()) {
		return regionFrames.size();
	}

	return frameIndices.empty() ? spriteSheet->getFrameCount() : frameIndices.size();
}

void AnimatedSprite::applyCurrentFrame() {
	std::size_t sequenceLength = getSequenceLength();
	if (sequenceLength == 0) {
		return;
	}

	if (!regionFrames.empty()) {
		if (const IntRect* region = spriteSheet->getRegion(regionFrames[currentFrame])) {
			setTextureRect(*region);
		}
		return;
	}

	std::size_t sheetFrameIndex = frameIndices.empty() ? currentFrame : frameIndices[currentFrame];
	/* An index the sheet has no frame for holds the previously displayed rectangle, like a missing
	 * region name above, rather than blanking the sprite with the empty rectangle `getFrameRect`
	 * returns for it. */
	if (sheetFrameIndex < spriteSheet->getFrameCount()) {
		setTextureRect(spriteSheet->getFrameRect(sheetFrameIndex));
	}
}

} /* namespace gl2d */
