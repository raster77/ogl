find_package(Threads REQUIRED)

add_executable(boids Main.cpp Flock.cpp WorkerPool.cpp TrailBuffer.cpp WorldGrid.cpp)

target_link_libraries(boids PRIVATE engine Threads::Threads)
