# Bunnymod XT can't hook the functions that print on Linux.
if (WIN32)
	add_plugin(console-qol filters.cpp lines.cpp output.cpp plugin.cpp record.cpp typed.cpp)
endif()
