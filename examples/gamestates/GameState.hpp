#ifndef GAMESTATE_HPP_
#define GAMESTATE_HPP_

namespace gl2d {
class Event;
class RenderWindow;
} /* namespace gl2d */

class GameStateManager;

/**
 * @brief Abstract base for one state of a state-stack-driven application (a menu, gameplay, a
 * pause overlay, ...), in the style of the classic "game state" pattern.
 *
 * A concrete state overrides handleEvent()/update()/render(), and requests its own transitions
 * (push a new state on top, pop itself, or replace the whole stack) through the GameStateManager
 * it was constructed with, rather than being told what comes next from the outside. onEnter()/
 * onExit() run exactly once per activation -- useful for a state that is constructed once and
 * pushed/popped repeatedly (e.g. a pause menu), where the constructor should not double as
 * "became active again".
 *
 * A state that overrides isTransparent() to return true lets the state beneath it in the stack
 * keep rendering underneath it, so a pause overlay can draw on top of the frozen gameplay behind
 * it instead of hiding it outright; isUpdatingBelow() additionally controls whether that state
 * below keeps *updating* while covered.
 */
class GameState {
public:
	/**
	 * @brief Builds a state bound to the manager it will request transitions through.
	 * @param manager The owning manager.
	 */
	explicit GameState(GameStateManager& manager) : manager(manager) {
	}

	virtual ~GameState() = default;

	GameState(const GameState&) = delete;
	GameState& operator=(const GameState&) = delete;

	/** @brief Called once, right after the manager makes this state active. */
	virtual void onEnter() {
	}

	/** @brief Called once, right before the manager removes this state from the stack. */
	virtual void onExit() {
	}

	/**
	 * @brief Handles one window event.
	 * @param event The event to handle.
	 */
	virtual void handleEvent(const gl2d::Event& event) = 0;

	/**
	 * @brief Advances the state's own logic.
	 * @param deltaTime Time elapsed since the previous frame, in seconds.
	 */
	virtual void update(float deltaTime) = 0;

	/**
	 * @brief Draws the state.
	 * @param window The window to draw into.
	 */
	virtual void render(gl2d::RenderWindow& window) = 0;

	/**
	 * @brief Whether the state beneath this one in the stack should still render underneath it.
	 * @return True to let the state below show through (a pause overlay, a dialog); false (the
	 * default) to fully replace it.
	 */
	virtual bool isTransparent() const {
		return false;
	}

	/**
	 * @brief Whether the state beneath this one in the stack should still update while this one
	 * is active. Only consulted when isTransparent() is also true.
	 * @return True to keep updating the state below (e.g. a toast notification over gameplay);
	 * false (the default) to freeze it, as a typical pause menu would.
	 */
	virtual bool isUpdatingBelow() const {
		return false;
	}

protected:
	/** @brief The manager this state requests push/pop/change transitions through. */
	GameStateManager& manager;
};

#endif /* GAMESTATE_HPP_ */
