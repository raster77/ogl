#ifndef GAMESTATEMANAGER_HPP_
#define GAMESTATEMANAGER_HPP_

#include "GameState.hpp"

#include <memory>
#include <vector>

namespace gl2d {
class Event;
class RenderWindow;
} /* namespace gl2d */

/**
 * @brief Owns a stack of GameState instances and drives whichever ones are currently active.
 *
 * States are pushed/popped/changed through requestPush()/requestPop()/requestChange() rather
 * than mutated immediately: a state calling one of these from inside its own update() or
 * handleEvent() must not have the very stack it is executing on rewritten out from under it, so
 * the request is queued and applied by applyPendingRequests() once the manager is done
 * dispatching to the stack for that call -- both handleEvent() and update() call it on the way
 * out.
 *
 * render() walks down from the top of the stack while states report isTransparent(), then draws
 * everything from that point back up to the top -- so a plain state renders alone, while a
 * transparent overlay (a pause menu, a dialog) renders on top of whatever is still visible
 * beneath it.
 */
class GameStateManager {
public:
	GameStateManager() = default;

	GameStateManager(const GameStateManager&) = delete;
	GameStateManager& operator=(const GameStateManager&) = delete;

	/**
	 * @brief Queues a new state to be pushed on top of the stack.
	 * @param state The state to push; ownership transfers to the manager.
	 */
	void requestPush(std::unique_ptr<GameState> state);

	/** @brief Queues the removal of the topmost state. A no-op if the stack is empty. */
	void requestPop();

	/**
	 * @brief Queues clearing the whole stack and pushing a single new state.
	 * @param state The state to become the sole entry on the stack; ownership transfers to the
	 * manager.
	 */
	void requestChange(std::unique_ptr<GameState> state);

	/**
	 * @brief Dispatches an event to the topmost state, then applies pending transitions.
	 * @param event The event to handle.
	 */
	void handleEvent(const gl2d::Event& event);

	/**
	 * @brief Updates the topmost state -- and, while it and each one below report
	 * isTransparent()/isUpdatingBelow(), the states beneath it too -- then applies pending
	 * transitions.
	 * @param deltaTime Time elapsed since the previous frame, in seconds.
	 */
	void update(float deltaTime);

	/**
	 * @brief Draws every state that is currently visible, deepest first.
	 * @param window The window to draw into.
	 */
	void render(gl2d::RenderWindow& window);

	/** @brief Returns whether the stack has no active state. */
	bool isEmpty() const {
		return states.empty();
	}

private:
	enum class RequestType { Push, Pop, Change };

	struct PendingRequest {
		RequestType type;
		std::unique_ptr<GameState> state;
	};

	void applyPendingRequests();

	std::vector<std::unique_ptr<GameState>> states;
	std::vector<PendingRequest> pendingRequests;
};

#endif /* GAMESTATEMANAGER_HPP_ */
