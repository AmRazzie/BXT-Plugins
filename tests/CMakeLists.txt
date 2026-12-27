# The tests have their own OpenGL functions, so they work without a screen.
set(camera "${CMAKE_SOURCE_DIR}/plugins/camera")
file(GLOB sources CONFIGURE_DEPENDS ${camera}/*.cpp ${camera}/cameras/*.cpp ${camera}/demos/*.cpp ${camera}/game/*.cpp
	${camera}/menu/*.cpp ${camera}/video/*.cpp)
# camera_fakes.cpp has these instead.
list(FILTER sources EXCLUDE REGEX "(capture|draw|mp4|pointer).cpp")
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
	add_executable(camera-video-tests camera_video.cpp ${camera}/video/ffmpeg.cpp
		${camera}/video/mp4.cpp ${camera}/video/process.cpp ${camera}/video/video.cpp)
	target_include_directories(camera-video-tests PRIVATE ${camera}/video)
	target_link_libraries(camera-video-tests PRIVATE mfplat mfreadwrite mfuuid ole32 psapi)
	target_compile_definitions(camera-video-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
	add_test(NAME camera-video COMMAND camera-video-tests)
endif()

set(presets "${CMAKE_SOURCE_DIR}/plugins/presets")
add_executable(presets-tests presets.cpp ${presets}/binds.cpp ${presets}/menu.cpp ${presets}/plugin.cpp
	${presets}/presets.cpp)
target_include_directories(presets-tests PRIVATE ${presets})
target_link_libraries(presets-tests PRIVATE sdk)
# The plugin finds the other plugins next to its own folder.
set_target_properties(presets-tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_CURRENT_BINARY_DIR}/presets-game/presets>")
add_test(NAME presets COMMAND presets-tests)

set(raw_input "${CMAKE_SOURCE_DIR}/plugins/raw-input")
add_executable(raw-input-tests raw_input.cpp)
target_include_directories(raw-input-tests PRIVATE ${raw_input})
target_link_libraries(raw-input-tests PRIVATE sdk)
if (WIN32)
	target_sources(raw-input-tests PRIVATE ${raw_input}/plugin.cpp)
	target_link_libraries(raw-input-tests PRIVATE user32)
endif()
add_test(NAME raw-input COMMAND raw-input-tests)
