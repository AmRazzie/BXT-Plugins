# Bunnymod XT can't hook the functions that print on Linux.
if (WIN32)
	add_plugin(console-qol earlier.cpp filters.cpp lines.cpp output.cpp plugin.cpp record.cpp screen.cpp typed.cpp
		window.cpp)
	target_link_libraries(console-qol PRIVATE opengl32 gdi32 user32)
endif()
