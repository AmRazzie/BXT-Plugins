#include "mouse.hpp"

namespace camera
{
	bool StillPointer::Correct(int& x, int& y, double now)
	{
		constexpr double LONG_ENOUGH = 0.25;
		if (since < 0 || x != last_x || y != last_y) {
			last_x = x;
			last_y = y;
			since = now;
		} else if (now - since >= LONG_ENOUGH) {
			still_x = x;
			still_y = y;
		}
		x -= still_x;
		y -= still_y;
		return x || y;
	}
}
