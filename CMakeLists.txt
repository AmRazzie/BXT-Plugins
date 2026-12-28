cmake_minimum_required(VERSION 3.18)
project(BXT-Plugins CXX)

if (NOT CMAKE_SIZEOF_VOID_P EQUAL 4 AND NOT CMAKE_CXX_FLAGS MATCHES "-m32")
	if (MSVC)
		message(FATAL_ERROR "The game is 32-bit, so add -A Win32.")
	endif()
	add_compile_options(-m32)
	add_link_options(-m32)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
# The plugins work without installing the Visual C++ runtime.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Without this, Visual Studio compiles the files of a plugin one after another.
if (MSVC)
	add_compile_options(/MP)
endif()

add_library(sdk INTERFACE)
target_include_directories(sdk INTERFACE sdk)
if (MSVC)
	target_compile_options(sdk INTERFACE /utf-8 /W3)
	target_compile_definitions(sdk INTERFACE _CRT_SECURE_NO_WARNINGS)
else()
	target_compile_definitions(sdk INTERFACE
		"__cdecl=__attribute__((cdecl))" "__fastcall=__attribute__((fastcall))" __stdcall=)
	target_compile_options(sdk INTERFACE -Wall -Wno-attributes -Wno-unused -Wno-write-strings)
endif()

# Builds a DLL plugin into bxt_plugins/<name>, which is ready to be copied to the game.
function(add_plugin name)
	set(folder "${CMAKE_BINARY_DIR}/bxt_plugins/${name}")
	add_library(${name} MODULE ${ARGN})
	target_link_libraries(${name} PRIVATE sdk)
	set_target_properties(${name} PROPERTIES
		PREFIX ""
		OUTPUT_NAME plugin
		CXX_VISIBILITY_PRESET hidden
		LIBRARY_OUTPUT_DIRECTORY "$<1:${folder}>"
		PDB_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/pdb/${name}>"
		# The import library isn't needed.
		ARCHIVE_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/lib/${name}>")
	if (NOT MSVC)
		target_link_options(${name} PRIVATE -static-libgcc -static-libstdc++ -Wl,--no-undefined)
	endif()
	foreach(file plugin.json README.md)
		configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${file}" "${folder}/${file}" COPYONLY)
	endforeach()
endfunction()

# Copies plugins/<name> to the same place.
function(add_luau_plugin source)
	get_filename_component(name "${source}" NAME)
	add_custom_target(${name} ALL
		COMMAND "${CMAKE_COMMAND}" -E copy_directory "${source}" "${CMAKE_BINARY_DIR}/bxt_plugins/${name}")
endfunction()

enable_testing()
file(GLOB plugins CONFIGURE_DEPENDS plugins/* examples/*)
foreach(plugin ${plugins})
	if (EXISTS "${plugin}/CMakeLists.txt")
		add_subdirectory("${plugin}")
	elseif (EXISTS "${plugin}/main.lua")
		add_luau_plugin("${plugin}")
	endif()
endforeach()
add_subdirectory(tests)
