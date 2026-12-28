#pragma once

#include <map>
#include <string>
#include <vector>

#include "level_draw.hpp"
#include "menu.hpp"

// What the camera does with the pictures and the videos in the tests.
struct FakeVideo
{
	std::vector<std::string> steps;
	bool can_capture = true;
	bool can_encode = true;
	bool can_write = true;
	int width = 0, height = 0, fps = 0;
	int bitrate = 0, quality = 0, encoder = 0;
	bool h265 = false;
	bool ffmpeg = false;
	int frames = 0;
	int sound_rate = 0;
	size_t sound = 0;
	int loudest = 0;
	bool sound_late = false;
	bool finished = false;
	struct File
	{
		int frames = 0, loudest = 0;
		size_t sound = 0;
	};
	// Every video is written on its own thread.
	std::map<std::string, File> files;
};
extern FakeVideo fake_video;

struct FakeDrawing
{
	struct Lines
	{
		float width;
		std::vector<camera::Line> lines;
	};
	int rectangles = 0;
	int last_width = 0; // Of the last rectangle.
	std::vector<Lines> lines;
	std::vector<camera::Line> boxes;
	std::vector<camera::LevelLines> level; // Into the camera's view.
};
extern FakeDrawing fake_drawing;
