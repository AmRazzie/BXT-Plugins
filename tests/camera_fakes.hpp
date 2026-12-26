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
	int frames = 0;
	bool finished = false;
};
extern FakeVideo fake_video;
