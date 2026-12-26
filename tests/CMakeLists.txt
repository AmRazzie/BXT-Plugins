# The tests have their own OpenGL functions, so they work without a screen.
set(camera "${CMAKE_SOURCE_DIR}/plugins/camera")
add_executable(camera-tests camera.cpp ${camera}/camera.cpp ${camera}/game.cpp ${camera}/plugin.cpp
	${camera}/saved.cpp)
target_include_directories(camera-tests PRIVATE ${camera})
target_link_libraries(camera-tests PRIVATE sdk)
if (WIN32)
	target_link_libraries(camera-tests PRIVATE opengl32)
endif()
add_test(NAME camera COMMAND camera-tests)
