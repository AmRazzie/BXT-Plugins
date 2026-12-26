# The plugin's parts, see plugin.hpp. The program for encoding videos is built on its own.
file(GLOB sources CONFIGURE_DEPENDS *.cpp cameras/*.cpp demos/*.cpp game/*.cpp menu/*.cpp video/*.cpp)
list(FILTER sources EXCLUDE REGEX "encoder_main.cpp")
add_plugin(camera ${sources})
target_include_directories(camera PRIVATE . cameras demos game menu video)
foreach(page CAMERAS.md DEMOS.md ENCODER.md TECHNICAL.md)
	configure_file(${page} "${CMAKE_BINARY_DIR}/bxt_plugins/camera/${page}" COPYONLY)
endforeach()
if (WIN32)
	# Some versions of Windows don't have these, and then only recording doesn't work.
	target_link_options(camera PRIVATE /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll)
	target_link_libraries(camera PRIVATE opengl32 mfplat mfreadwrite mfuuid ole32 delayimp)

	include(ExternalProject)
	ExternalProject_Add(video-encoder
		SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/video/encoder"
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
