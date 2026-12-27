# The tests have their own OpenGL functions, so they work without a screen.
set(camera "${CMAKE_SOURCE_DIR}/plugins/camera")
file(GLOB sources CONFIGURE_DEPENDS ${camera}/*.cpp ${camera}/cameras/*.cpp ${camera}/demos/*.cpp ${camera}/game/*.cpp
	${camera}/menu/*.cpp ${camera}/video/*.cpp)
# camera_fakes.cpp has these instead.
list(FILTER sources EXCLUDE REGEX "(capture|draw|encoder_main|mp4|pointer).cpp")
add_executable(camera-tests camera.cpp camera_fakes.cpp ${sources})
target_include_directories(camera-tests PRIVATE ${camera} ${camera}/cameras ${camera}/demos ${camera}/game ${camera}/menu ${camera}/video)
find_package(Threads REQUIRED)
target_link_libraries(camera-tests PRIVATE sdk Threads::Threads)
if (WIN32)
	# So that the headers don't expect the functions of OpenGL to be in a DLL.
	target_compile_definitions(camera-tests PRIVATE _GDI32_)
endif()
add_test(NAME camera COMMAND camera-tests)

if (WIN32)
	# Makes a real video and reads it back.
	add_executable(camera-video-tests camera_video.cpp ${camera}/video/encoder_process.cpp ${camera}/video/ffmpeg.cpp
		${camera}/video/mp4.cpp ${camera}/video/process.cpp ${camera}/video/video.cpp)
	target_include_directories(camera-video-tests PRIVATE ${camera}/video)
	target_link_libraries(camera-video-tests PRIVATE mfplat mfreadwrite mfuuid ole32 psapi)
	target_compile_definitions(camera-video-tests PRIVATE _CRT_SECURE_NO_WARNINGS
		"PROGRAM=L\"${CMAKE_BINARY_DIR}/bxt_plugins/camera/video-encoder.exe\"")
	add_dependencies(camera-video-tests video-encoder)
	add_test(NAME camera-video COMMAND camera-video-tests)
endif()
