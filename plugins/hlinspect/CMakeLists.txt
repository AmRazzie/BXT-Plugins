add_plugin(hlinspect commands.cpp demo.cpp draw.cpp filter.cpp game.cpp input.cpp known.cpp menu.cpp names.cpp pages.cpp pick.cpp plugin.cpp
	presets.cpp scene.cpp show.cpp smooth.cpp track.cpp typing.cpp)
if (WIN32)
	target_link_libraries(hlinspect PRIVATE opengl32)
else()
	target_link_libraries(hlinspect PRIVATE GL)
endif()
configure_file(LICENSE.txt "${CMAKE_BINARY_DIR}/bxt_plugins/hlinspect/LICENSE.txt" COPYONLY)
