#pragma once

#include <cstdint>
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

		// These return false if it's not possible, and then Error() tells why.
		bool SavePlayer(const int window[4]);
		// Copies the camera's view, puts the player's view back and starts reading the picture from the graphics card. The
		// count is what the picture gets from Fetch().
		bool TakePicture(int count);
		// Draws the last picture with a black border. Does nothing if there isn't one.
		void DrawPicture(const int rectangle[4], int border);

		// Gets the oldest picture, if it's time for it. Reading it right after TakePicture() would make the game wait, so
		// the last ones are only returned with flush. The pixels are BGRA from the bottom to the top.
		bool Fetch(std::vector<uint8_t>& pixels, int& count, bool flush);

		int Width() const { return width; }
		int Height() const { return height; }
		const std::string& Error() const { return error; }
		void Release();

	private:
		static constexpr int BUFFERS = 3;

		struct Image
		{
			unsigned texture = 0, framebuffer = 0;
		};

		bool Prepare(int new_width, int new_height);
		bool MakeImage(Image& image);
		void CopyTo(const Image& image);
		void Draw(const Image& image, const int rectangle[4], bool smaller, int border);
		bool Fail(const std::string& text);

		void* context = nullptr;
		int window[4] = {};
		int width = 0, height = 0;
		Image player, picture;
		bool has_picture = false;
		unsigned buffers[BUFFERS] = {};
		int counts[BUFFERS] = {};
		int next = 0, waiting = 0;
		std::string error;
	};
}
