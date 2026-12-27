#pragma once

#include <atomic>
#include <cstdint>

namespace raw_input
{
	struct Point
	{
		long x, y;
	};

	struct Area
	{
		long left, top, width, height;
	};

	// The position that the game's client library sees. The client puts the cursor in the center of the window, and the
	// next time it looks, the distance from there is how much the mouse has moved.
	//
	// Atomic because the client reads the position on its own thread if the game was started with -mousethread.
	class RawMouse
	{
	public:
		void Set(Point position)
		{
			x = position.x;
			y = position.y;
		}

		void Move(long dx, long dy)
		{
			x += dx;
			y += dy;
		}

		// Tablets and remote desktops send positions from 0 to 65535 instead of movement.
		void MoveTo(long absolute_x, long absolute_y, const Area& screen)
		{
			const Point now{
				screen.left + static_cast<long>(static_cast<int64_t>(absolute_x) * screen.width / 65536),
				screen.top + static_cast<long>(static_cast<int64_t>(absolute_y) * screen.height / 65536),
			};
			if (has_absolute)
				Move(now.x - last_absolute.x, now.y - last_absolute.y);
			last_absolute = now;
			has_absolute = true;
		}

		// The next position has nothing to be compared with.
		void ForgetAbsolute() { has_absolute = false; }

		Point Position() const { return { x, y }; }

	private:
		std::atomic<long> x{ 0 }, y{ 0 };
		Point last_absolute{};
		bool has_absolute = false;
	};
}
