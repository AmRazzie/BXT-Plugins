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

# The program is in a folder like the one of the plugin, because it looks for the other plugins next to that folder.
# On Windows it starts itself again to crash in many ways, some of them in debugger-tests-crash.
set(debugger "${CMAKE_SOURCE_DIR}/plugins/Debugger")
add_executable(debugger-tests debugger.cpp ${debugger}/crash.cpp ${debugger}/crash_known.cpp ${debugger}/crash_text.cpp ${debugger}/explain.cpp
	${debugger}/log.cpp ${debugger}/plugin.cpp ${debugger}/plugins.cpp ${debugger}/times.cpp)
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

# This one also has its own OpenGL functions.
set(hlinspect "${CMAKE_SOURCE_DIR}/plugins/hlinspect")
file(GLOB sources CONFIGURE_DEPENDS ${hlinspect}/*.cpp)
list(FILTER sources EXCLUDE REGEX "/draw.cpp")
add_executable(hlinspect-tests hlinspect.cpp ${sources})
target_include_directories(hlinspect-tests PRIVATE ${hlinspect})
target_link_libraries(hlinspect-tests PRIVATE sdk)
target_compile_definitions(hlinspect-tests PRIVATE "HLI_DEMO=\"${CMAKE_CURRENT_SOURCE_DIR}/hlinspect_2.0.demodata\"")
if (WIN32)
	target_compile_definitions(hlinspect-tests PRIVATE _GDI32_)
endif()
add_test(NAME hlinspect COMMAND hlinspect-tests)
