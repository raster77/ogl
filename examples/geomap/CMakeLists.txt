add_executable(geomap Main.cpp)

target_link_libraries(geomap PRIVATE engine)
target_include_directories(geomap PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
