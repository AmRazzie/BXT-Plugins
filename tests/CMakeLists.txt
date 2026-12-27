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

# The program is in a folder like the one of the plugin, because it looks for the other plugins next to that folder.
# On Windows it starts itself again to crash in many ways, some of them in debugger-tests-crash.
set(debugger "${CMAKE_SOURCE_DIR}/plugins/Debugger")
add_executable(debugger-tests debugger.cpp ${debugger}/crash.cpp ${debugger}/crash_text.cpp ${debugger}/explain.cpp
	${debugger}/plugin.cpp ${debugger}/plugins.cpp)
target_include_directories(debugger-tests PRIVATE ${debugger})
target_link_libraries(debugger-tests PRIVATE sdk)
set_target_properties(debugger-tests PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_CURRENT_BINARY_DIR}/bxt_plugins/Debugger>")
if (WIN32)
	add_library(debugger-tests-crash MODULE debugger_crash.cpp)
	target_link_libraries(debugger-tests-crash PRIVATE sdk)
	set_target_properties(debugger-tests-crash PROPERTIES PREFIX "" OUTPUT_NAME plugin
		LIBRARY_OUTPUT_DIRECTORY "$<1:${CMAKE_CURRENT_BINARY_DIR}/bxt_plugins/crasher>")
	add_dependencies(debugger-tests debugger-tests-crash)
endif()
add_test(NAME debugger COMMAND debugger-tests)
