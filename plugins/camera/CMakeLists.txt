add_plugin(camera camera.cpp cameras.cpp capture.cpp demos.cpp draw.cpp encoder_process.cpp follow.cpp game.cpp menu.cpp mouse.cpp mp4.cpp plugin.cpp playback.cpp pointer.cpp recording.cpp saved.cpp sound.cpp video.cpp)
foreach(page ENCODER.md TECHNICAL.md)
	configure_file(${page} "${CMAKE_BINARY_DIR}/bxt_plugins/camera/${page}" COPYONLY)
endforeach()
if (WIN32)
	# Some versions of Windows don't have these, and then only recording doesn't work.
	target_link_options(camera PRIVATE /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll)
	target_link_libraries(camera PRIVATE opengl32 mfplat mfreadwrite mfuuid ole32 delayimp)

	include(ExternalProject)
	ExternalProject_Add(video-encoder
		SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/encoder"
		BINARY_DIR "${CMAKE_BINARY_DIR}/video-encoder"
		CMAKE_GENERATOR "${CMAKE_GENERATOR}"
		CMAKE_GENERATOR_PLATFORM x64
		CMAKE_ARGS "-DOUTPUT=${CMAKE_BINARY_DIR}/bxt_plugins/camera"
		BUILD_ALWAYS ON
		INSTALL_COMMAND "")
else()
	find_package(Threads REQUIRED)
	target_link_libraries(camera PRIVATE GL Threads::Threads)
endif()
