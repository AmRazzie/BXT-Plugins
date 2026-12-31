#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace camera
{
	// Copies what the game has drawn, and draws it again.
	//
	// The camera's view is drawn over the whole window for a video, so the player's view is saved before that and put
	// back after it. Rectangles are x, y from the bottom, width and height, in real pixels.
	class Capture
	{
	public:
		~Capture();

		// These return false if it's not possible, and then Error() tells why. The size is the width and height of the
		// pictures from Fetch(), and can be smaller than the window.
		bool SavePlayer(const int window[4], const int size[2]);
		// Copies the camera's view, puts the player's view back and starts reading the picture from the graphics card. The
		// count is what the picture gets from Fetch(). If there's an only_on_screen, it draws more into the view, which is in
		// DrawPicture() but not in Fetch().
		bool TakePicture(int count, const std::function<void()>& only_on_screen, bool wait_for_hud = false);
		// After a TakePicture() that waits: puts the camera's view on the screen again, calls draw_hud, copies that and puts
		// back what was there. Without draw_hud, the picture stays as it is.
		bool AddHud(const std::function<void()>& draw_hud);
		// Copies everything that is on the screen now, also for Fetch().
		bool TakeScreen(const int window[4], const int size[2], int count);
		// Draws the last picture with a black border. Does nothing if there isn't one.
		void DrawPicture(const int rectangle[4], int border);

		// Gets the oldest picture, if it's time for it. Reading it right after TakePicture() would make the game wait, so
		// the last ones are only returned with flush. The pixels are BGRA from the bottom to the top.
		bool Fetch(std::vector<uint8_t>& pixels, int& count, bool flush);

		const std::string& Error() const { return error; }
		void Release();

	private:
		static constexpr int BUFFERS = 3;

		struct Image
		{
			unsigned texture = 0, framebuffer = 0;
		};

		bool Prepare(int new_width, int new_height, const int new_size[2]);
		bool MakeImage(Image& image, int image_width, int image_height);
		void CopyTo(const Image& image);
		void CopyForScreen(const std::function<void()>& draw);
		// Starts reading the picture.
		bool Read(int count);
		bool Finish(int count);
		void Draw(const Image& image, const int rectangle[4], int filter, int border);
		bool Fail(const std::string& text);

		void* context = nullptr;
		int window[4] = {};
		int width = 0, height = 0;
		int size[2] = {};
		Image player, picture;
		Image small_picture; // Only if the size isn't the window's.
		Image screen_picture; // Only if something was drawn into the view after the picture.
		bool has_picture = false, has_screen_picture = false;
		unsigned buffers[BUFFERS] = {};
		int counts[BUFFERS] = {};
		int next = 0, waiting = 0;
		int waiting_count = 0; // For the picture that waits for the HUD.
		std::string error;
	};
}
