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

set(presets "${CMAKE_SOURCE_DIR}/plugins/presets")
add_executable(presets-tests presets.cpp ${presets}/binds.cpp ${presets}/menu.cpp ${presets}/plugin.cpp
	${presets}/presets.cpp)
target_include_directories(presets-tests PRIVATE ${presets})
target_link_libraries(presets-tests PRIVATE sdk)
# The plugin finds the other plugins next to its own folder.
set_target_properties(presets-tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_CURRENT_BINARY_DIR}/presets-game/presets>")
add_test(NAME presets COMMAND presets-tests)
