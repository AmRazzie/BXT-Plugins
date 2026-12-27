# Bunnymod XT can't hook the functions that print on Linux.
if (WIN32)
	add_plugin(console filters.cpp lines.cpp plugin.cpp)
endif()
