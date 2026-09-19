#include "GameStateManager.hpp"

void GameStateManager::requestPush(std::unique_ptr<GameState> state) {
	pendingRequests.push_back(PendingRequest{RequestType::Push, std::move(state)});
}

void GameStateManager::requestPop() {
	pendingRequests.push_back(PendingRequest{RequestType::Pop, nullptr});
}

void GameStateManager::requestChange(std::unique_ptr<GameState> state) {
	pendingRequests.push_back(PendingRequest{RequestType::Change, std::move(state)});
}

void GameStateManager::handleEvent(const gl2d::Event& event) {
	if (!states.empty()) {
		states.back()->handleEvent(event);
	}

	applyPendingRequests();
}

void GameStateManager::update(float deltaTime) {
	for (std::size_t i = states.size(); i-- > 0;) {
		states[i]->update(deltaTime);

		if (!states[i]->isTransparent() || !states[i]->isUpdatingBelow()) {
			break;
		}
	}

	applyPendingRequests();
}

void GameStateManager::render(gl2d::RenderWindow& window) {
	if (states.empty()) {
		return;
	}

	/* Walk down from the top while each state reports isTransparent(), to find the deepest
	 * state that is still visible, then draw back up to the top. */
	std::size_t firstVisible = states.size() - 1;
	while (firstVisible > 0 && states[firstVisible]->isTransparent()) {
		firstVisible--;
	}

	for (std::size_t i = firstVisible; i < states.size(); i++) {
		states[i]->render(window);
	}
}

void GameStateManager::applyPendingRequests() {
	if (pendingRequests.empty()) {
		return;
	}

	for (PendingRequest& request : pendingRequests) {
		switch (request.type) {
		case RequestType::Push:
			states.push_back(std::move(request.state));
			states.back()->onEnter();
			break;

		case RequestType::Pop:
			if (!states.empty()) {
				states.back()->onExit();
				states.pop_back();
			}
			break;

		case RequestType::Change:
			while (!states.empty()) {
				states.back()->onExit();
				states.pop_back();
			}
			states.push_back(std::move(request.state));
			states.back()->onEnter();
			break;
		}
	}

	pendingRequests.clear();
}
