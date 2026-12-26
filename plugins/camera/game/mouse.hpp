#pragma once

#include <string>

namespace camera
{
	// Gets how far the mouse moved since the last call, in pixels, and moves the pointer back to the middle of the window.
	// Returns false if the player uses another window.
	bool MovePointer(int middle_x, int middle_y, int& x, int& y);

	// Where the pointer is and can be, for bxt_camera_status.
	std::string PointerText();

	// The game can also move the pointer, to a slightly different place. That looks like the mouse moves by the same
	// distance in every frame, so this finds it and takes it away.
	class StillPointer
	{
	public:
		// Returns false if the mouse didn't move.
		bool Correct(int& x, int& y, double now);

	private:
		int still_x = 0, still_y = 0;
		int last_x = 0, last_y = 0;
		double since = -1;
	};
}
