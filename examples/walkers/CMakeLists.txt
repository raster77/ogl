add_executable(walkers Main.cpp Genetics.cpp Creature.cpp Population.cpp)

target_link_libraries(walkers PRIVATE engine)
target_include_directories(walkers PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
