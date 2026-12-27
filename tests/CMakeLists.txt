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

set(console "${CMAKE_SOURCE_DIR}/plugins/console-qol")
find_package(Threads REQUIRED)
add_executable(console-qol-tests console_qol.cpp ${console}/filters.cpp ${console}/lines.cpp
	${console}/output.cpp ${console}/plugin.cpp ${console}/record.cpp ${console}/typed.cpp)
target_include_directories(console-qol-tests PRIVATE ${console})
target_link_libraries(console-qol-tests PRIVATE sdk Threads::Threads ${CMAKE_DL_LIBS})
add_test(NAME console-qol-old-console COMMAND console-qol-tests)
add_test(NAME console-qol-new-console COMMAND console-qol-tests new)
# Both write the plugin's files to the same place.
set_tests_properties(console-qol-old-console console-qol-new-console PROPERTIES RUN_SERIAL TRUE)
