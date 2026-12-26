# The tests have their own OpenGL functions, so they work without a screen.
set(camera "${CMAKE_SOURCE_DIR}/plugins/camera")
add_executable(camera-tests camera.cpp camera_fakes.cpp ${camera}/camera.cpp ${camera}/cameras.cpp ${camera}/demos.cpp ${camera}/follow.cpp ${camera}/encoder_process.cpp ${camera}/game.cpp ${camera}/menu.cpp ${camera}/plugin.cpp
	${camera}/saved.cpp ${camera}/mouse.cpp ${camera}/playback.cpp ${camera}/recording.cpp ${camera}/sound.cpp ${camera}/video.cpp)
target_include_directories(camera-tests PRIVATE ${camera})
find_package(Threads REQUIRED)
target_link_libraries(camera-tests PRIVATE sdk Threads::Threads)
if (WIN32)
	# So that the headers don't expect the functions of OpenGL to be in a DLL.
	target_compile_definitions(camera-tests PRIVATE _GDI32_)
endif()
add_test(NAME camera COMMAND camera-tests)

if (WIN32)
	# Makes a real video and reads it back.
	add_executable(camera-video-tests camera_video.cpp ${camera}/encoder_process.cpp ${camera}/mp4.cpp ${camera}/video.cpp)
	target_include_directories(camera-video-tests PRIVATE ${camera})
	target_link_libraries(camera-video-tests PRIVATE mfplat mfreadwrite mfuuid ole32 psapi)
	target_compile_definitions(camera-video-tests PRIVATE _CRT_SECURE_NO_WARNINGS
		"PROGRAM=L\"${CMAKE_BINARY_DIR}/bxt_plugins/camera/video-encoder.exe\"")
	add_dependencies(camera-video-tests video-encoder)
	add_test(NAME camera-video COMMAND camera-video-tests)
endif()
