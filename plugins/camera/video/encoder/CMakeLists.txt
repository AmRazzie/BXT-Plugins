# video-encoder.exe is a 64-bit program, unlike the plugins, so it's built on its own.
cmake_minimum_required(VERSION 3.18)
project(video-encoder CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(video-encoder ../encoder_main.cpp ../mp4.cpp)
target_compile_options(video-encoder PRIVATE /utf-8 /W3)
target_compile_definitions(video-encoder PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_options(video-encoder PRIVATE /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll)
target_link_libraries(video-encoder PRIVATE mfplat mfreadwrite mfuuid ole32 delayimp)
set_target_properties(video-encoder PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${OUTPUT}>")
