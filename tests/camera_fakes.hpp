#pragma once

#include <string>
#include <vector>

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
	int frames = 0;
	int sound_rate = 0;
	size_t sound = 0;
	int loudest = 0;
	bool sound_late = false;
	bool finished = false;
};
extern FakeVideo fake_video;
