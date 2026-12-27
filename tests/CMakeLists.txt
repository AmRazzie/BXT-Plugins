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

set(console "${CMAKE_SOURCE_DIR}/plugins/console")
find_package(Threads REQUIRED)
add_executable(console-tests console.cpp ${console}/filters.cpp ${console}/lines.cpp ${console}/plugin.cpp)
target_include_directories(console-tests PRIVATE ${console})
target_link_libraries(console-tests PRIVATE sdk Threads::Threads ${CMAKE_DL_LIBS})
add_test(NAME console COMMAND console-tests)
