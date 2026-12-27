# Raw input is a part of Windows, and Bunnymod XT can't hook other functions on Linux.
if (WIN32)
	add_plugin(raw-input plugin.cpp)
	target_link_libraries(raw-input PRIVATE user32)
endif()
