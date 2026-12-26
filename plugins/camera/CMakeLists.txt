add_plugin(camera camera.cpp capture.cpp encoder_process.cpp game.cpp mouse.cpp mp4.cpp plugin.cpp playback.cpp pointer.cpp recording.cpp saved.cpp sound.cpp video.cpp)
if (WIN32)
	# Some versions of Windows don't have these, and then only recording doesn't work.
	target_link_options(camera PRIVATE /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll)
	target_link_libraries(camera PRIVATE opengl32 mfplat mfreadwrite mfuuid ole32 delayimp)

	add_executable(video-encoder encoder_main.cpp mp4.cpp)
	target_link_options(video-encoder PRIVATE /LARGEADDRESSAWARE /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll)
	target_link_libraries(video-encoder PRIVATE sdk mfplat mfreadwrite mfuuid ole32 delayimp)
	set_target_properties(video-encoder PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/bxt_plugins/camera>"
		PDB_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/pdb/video-encoder>")
else()
	find_package(Threads REQUIRED)
	target_link_libraries(camera PRIVATE GL Threads::Threads)
endif()
