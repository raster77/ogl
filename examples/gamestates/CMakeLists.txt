add_executable(gamestates
	Main.cpp
	GameStateManager.cpp
	MenuState.cpp
	PlayState.cpp
	PauseState.cpp
)

target_link_libraries(gamestates PRIVATE engine)
