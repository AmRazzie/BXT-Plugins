#include "capture.hpp"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <GL/gl.h>
#else
#include <GL/gl.h>
// Without the X11 headers, which aren't always there.
extern "C" {
	void* glXGetCurrentContext();
	void (*glXGetProcAddressARB(const GLubyte* name))();
}
#endif

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace camera
{
	namespace
	{
		constexpr GLenum READ_FRAMEBUFFER = 0x8CA8, DRAW_FRAMEBUFFER = 0x8CA9;
		constexpr GLenum READ_FRAMEBUFFER_BINDING = 0x8CAA, DRAW_FRAMEBUFFER_BINDING = 0x8CA6;
		constexpr GLenum COLOR_ATTACHMENT0 = 0x8CE0, FRAMEBUFFER_COMPLETE = 0x8CD5;
		constexpr GLenum PIXEL_PACK_BUFFER = 0x88EB, PIXEL_PACK_BUFFER_BINDING = 0x88ED;
		constexpr GLenum STREAM_READ = 0x88E1, READ_ONLY = 0x88B8;
		constexpr GLenum TEXTURE0 = 0x84C0, MAX_TEXTURE_UNITS = 0x84E2, CURRENT_PROGRAM = 0x8B8D;
		constexpr GLenum BGRA = 0x80E1, CLAMP_TO_EDGE = 0x812F, TEXTURE_CUBE_MAP = 0x8513, TEXTURE_3D = 0x806F;

		// Newer than what Windows has in its OpenGL library.
		struct
		{
			void (APIENTRY* GenFramebuffers)(GLsizei, GLuint*);
			void (APIENTRY* DeleteFramebuffers)(GLsizei, const GLuint*);
			void (APIENTRY* BindFramebuffer)(GLenum, GLuint);
			void (APIENTRY* FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
			GLenum (APIENTRY* CheckFramebufferStatus)(GLenum);
			void (APIENTRY* BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
			void (APIENTRY* GenerateMipmap)(GLenum);
			void (APIENTRY* GenBuffers)(GLsizei, GLuint*);
			void (APIENTRY* DeleteBuffers)(GLsizei, const GLuint*);
			void (APIENTRY* BindBuffer)(GLenum, GLuint);
			void (APIENTRY* BufferData)(GLenum, ptrdiff_t, const void*, GLenum);
			void* (APIENTRY* MapBuffer)(GLenum, GLenum);
			GLboolean (APIENTRY* UnmapBuffer)(GLenum);
			void (APIENTRY* ActiveTexture)(GLenum);
			void (APIENTRY* UseProgram)(GLuint); // Can be missing, and then the game doesn't use it either.
		} gl;

		void* CurrentContext()
		{
			#ifdef _WIN32
			return wglGetCurrentContext();
			#else
			return glXGetCurrentContext();
			#endif
		}

		template<typename T>
		bool Load(T& function, const char* name)
		{
			for (const auto suffix : { "", "EXT", "ARB" }) {
				const auto full_name = std::string(name) + suffix;
				#ifdef _WIN32
				function = reinterpret_cast<T>(wglGetProcAddress(full_name.c_str()));
				#else
				function = reinterpret_cast<T>(glXGetProcAddressARB(reinterpret_cast<const GLubyte*>(full_name.c_str())));
				#endif
				if (function)
					return true;
			}
			return false;
		}

		bool LoadFunctions()
		{
			Load(gl.UseProgram, "glUseProgram");
			return Load(gl.GenFramebuffers, "glGenFramebuffers")
				&& Load(gl.DeleteFramebuffers, "glDeleteFramebuffers")
				&& Load(gl.BindFramebuffer, "glBindFramebuffer")
				&& Load(gl.FramebufferTexture2D, "glFramebufferTexture2D")
				&& Load(gl.CheckFramebufferStatus, "glCheckFramebufferStatus")
				&& Load(gl.BlitFramebuffer, "glBlitFramebuffer")
				&& Load(gl.GenerateMipmap, "glGenerateMipmap")
				&& Load(gl.GenBuffers, "glGenBuffers")
				&& Load(gl.DeleteBuffers, "glDeleteBuffers")
				&& Load(gl.BindBuffer, "glBindBuffer")
				&& Load(gl.BufferData, "glBufferData")
				&& Load(gl.MapBuffer, "glMapBuffer")
				&& Load(gl.UnmapBuffer, "glUnmapBuffer")
				&& Load(gl.ActiveTexture, "glActiveTexture");
		}

		GLint Get(GLenum name)
		{
			GLint value = 0;
			glGetIntegerv(name, &value);
			return value;
		}

		void TurnEverythingOff()
		{
			for (int i = std::min(std::max(Get(MAX_TEXTURE_UNITS), 1), 8) - 1; i >= 0; --i) {
				gl.ActiveTexture(TEXTURE0 + i);
				for (const auto target : { static_cast<GLenum>(GL_TEXTURE_1D), static_cast<GLenum>(GL_TEXTURE_2D), TEXTURE_3D, TEXTURE_CUBE_MAP })
					glDisable(target);
				for (const auto coordinate : { GL_TEXTURE_GEN_S, GL_TEXTURE_GEN_T, GL_TEXTURE_GEN_R, GL_TEXTURE_GEN_Q })
					glDisable(coordinate);
			}
			for (const auto capability : { GL_SCISSOR_TEST, GL_BLEND, GL_ALPHA_TEST, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_CULL_FACE,
				GL_FOG, GL_LIGHTING, GL_COLOR_LOGIC_OP, GL_POLYGON_STIPPLE, GL_POLYGON_OFFSET_FILL })
				glDisable(capability);
		}

		// Puts back what the game was using.
		class Bindings
		{
		public:
			Bindings()
				: read(Get(READ_FRAMEBUFFER_BINDING))
				, draw(Get(DRAW_FRAMEBUFFER_BINDING))
				, buffer(Get(PIXEL_PACK_BUFFER_BINDING))
			{
				glPushAttrib(GL_ALL_ATTRIB_BITS);
				glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
			}

			~Bindings()
			{
				gl.BindFramebuffer(READ_FRAMEBUFFER, read);
				gl.BindFramebuffer(DRAW_FRAMEBUFFER, draw);
				gl.BindBuffer(PIXEL_PACK_BUFFER, buffer);
				glPopClientAttrib();
				glPopAttrib();
			}

			const GLuint read, draw, buffer;
		};
	}

	Capture::~Capture()
	{
		Release();
	}

	bool Capture::Fail(const std::string& text)
	{
		error = text;
		return false;
	}

	void Capture::Release()
	{
		// They went away together with the old context.
		if (context && context == CurrentContext()) {
			for (const auto image : { &player, &picture, &small_picture, &screen_picture }) {
				gl.DeleteFramebuffers(1, &image->framebuffer);
				glDeleteTextures(1, &image->texture);
			}
			gl.DeleteBuffers(BUFFERS, buffers);
		}
		context = nullptr;
		player = picture = small_picture = screen_picture = {};
		std::fill(std::begin(buffers), std::end(buffers), 0);
		width = height = size[0] = size[1] = 0;
		has_picture = has_screen_picture = false;
		next = waiting = 0;
	}

	bool Capture::MakeImage(Image& image, int image_width, int image_height)
	{
		glGenTextures(1, &image.texture);
		glBindTexture(GL_TEXTURE_2D, image.texture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, CLAMP_TO_EDGE);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image_width, image_height, 0, BGRA, GL_UNSIGNED_BYTE, nullptr);

		gl.GenFramebuffers(1, &image.framebuffer);
		gl.BindFramebuffer(DRAW_FRAMEBUFFER, image.framebuffer);
		gl.FramebufferTexture2D(DRAW_FRAMEBUFFER, COLOR_ATTACHMENT0, GL_TEXTURE_2D, image.texture, 0);
		return gl.CheckFramebufferStatus(DRAW_FRAMEBUFFER) == FRAMEBUFFER_COMPLETE;
	}

	bool Capture::Prepare(int new_width, int new_height, const int new_size[2])
	{
		if (context && context == CurrentContext() && width == new_width && height == new_height
			&& size[0] == new_size[0] && size[1] == new_size[1])
			return true;
		Release();
		if (new_width <= 0 || new_height <= 0 || new_size[0] <= 0 || new_size[1] <= 0 || !CurrentContext())
			return Fail("there is nothing to record");
		if (!LoadFunctions())
			return Fail("the graphics driver doesn't have the needed functions of OpenGL");

		const Bindings bindings;
		context = CurrentContext();
		width = new_width;
		height = new_height;
		std::copy(new_size, new_size + 2, size);
		gl.ActiveTexture(TEXTURE0);
		if (!MakeImage(player, width, height) || !MakeImage(picture, width, height)
			|| ((size[0] != width || size[1] != height) && !MakeImage(small_picture, size[0], size[1]))) {
			Release();
			return Fail("the graphics driver couldn't make a picture of this size");
		}

		gl.GenBuffers(BUFFERS, buffers);
		for (const auto buffer : buffers) {
			gl.BindBuffer(PIXEL_PACK_BUFFER, buffer);
			gl.BufferData(PIXEL_PACK_BUFFER, static_cast<ptrdiff_t>(size[0]) * size[1] * 4, nullptr, STREAM_READ);
		}
		return true;
	}

	// This also works if the game draws with antialiasing.
	void Capture::CopyTo(const Image& image)
	{
		const Bindings bindings;
		glDisable(GL_SCISSOR_TEST);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		// The game draws there, so that's where to copy from.
		gl.BindFramebuffer(READ_FRAMEBUFFER, bindings.draw);
		gl.BindFramebuffer(DRAW_FRAMEBUFFER, image.framebuffer);
		gl.BlitFramebuffer(window[0], window[1], window[0] + width, window[1] + height, 0, 0, width, height,
			GL_COLOR_BUFFER_BIT, GL_NEAREST);
	}

	void Capture::Draw(const Image& image, const int rectangle[4], int filter, int border)
	{
		glPushAttrib(GL_ALL_ATTRIB_BITS);
		const GLuint program = gl.UseProgram ? Get(CURRENT_PROGRAM) : 0;
		if (program)
			gl.UseProgram(0);
		TurnEverythingOff();
		glDepthMask(GL_FALSE);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

		if (border > 0) {
			glEnable(GL_SCISSOR_TEST);
			glScissor(rectangle[0] - border, rectangle[1] - border, rectangle[2] + 2 * border, rectangle[3] + 2 * border);
			glClearColor(0, 0, 0, 1);
			glClear(GL_COLOR_BUFFER_BIT);
			glDisable(GL_SCISSOR_TEST);
		}

		glEnable(GL_TEXTURE_2D);
		glBindTexture(GL_TEXTURE_2D, image.texture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
		glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
		glViewport(rectangle[0], rectangle[1], rectangle[2], rectangle[3]);

		for (const auto matrix : { GL_TEXTURE, GL_PROJECTION, GL_MODELVIEW }) {
			glMatrixMode(matrix);
			glPushMatrix();
			glLoadIdentity();
		}
		glBegin(GL_QUADS);
		for (const auto corner : { 0, 1, 3, 2 }) {
			const float x = static_cast<float>(corner & 1), y = static_cast<float>(corner >> 1);
			glTexCoord2f(x, y);
			glVertex2f(2 * x - 1, 2 * y - 1);
		}
		glEnd();
		for (const auto matrix : { GL_MODELVIEW, GL_PROJECTION, GL_TEXTURE }) {
			glMatrixMode(matrix);
			glPopMatrix();
		}

		if (program)
			gl.UseProgram(program);
		glPopAttrib();
	}

	bool Capture::SavePlayer(const int new_window[4], const int new_size[2])
	{
		if (!Prepare(new_window[2], new_window[3], new_size))
			return false;
		std::copy(new_window, new_window + 4, window);
		CopyTo(player);
		return true;
	}

	// If this doesn't work, the picture on the screen is the same as in the video.
	void Capture::CopyForScreen(const std::function<void()>& draw)
	{
		has_screen_picture = false;
		if (!draw)
			return;
		const Bindings bindings;
		gl.ActiveTexture(TEXTURE0);
		if (!screen_picture.texture && !MakeImage(screen_picture, width, height))
			return;
		gl.BindFramebuffer(DRAW_FRAMEBUFFER, bindings.draw);
		const GLuint program = gl.UseProgram ? Get(CURRENT_PROGRAM) : 0;
		if (program)
			gl.UseProgram(0);
		TurnEverythingOff();
		draw();
		CopyTo(screen_picture);
		if (program)
			gl.UseProgram(program);
		gl.ActiveTexture(TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, screen_picture.texture);
		gl.GenerateMipmap(GL_TEXTURE_2D);
		has_screen_picture = true;
	}

	bool Capture::TakePicture(int count, const std::function<void()>& only_on_screen, bool wait_for_hud)
	{
		if (!context || context != CurrentContext())
			return Fail("the game's window was made again");

		CopyTo(picture);
		CopyForScreen(only_on_screen);
		Draw(player, window, GL_NEAREST, 0);
		has_picture = true;
		if (wait_for_hud) {
			waiting_count = count;
			return true;
		}
		return Finish(count);
	}

	bool Capture::AddHud(const std::function<void()>& draw_hud)
	{
		if (!context || context != CurrentContext())
			return Fail("the game's window was made again");
		if (draw_hud) {
			// The player's view is in there until the next picture anyway.
			CopyTo(player);
			Draw(picture, window, GL_NEAREST, 0);
			draw_hud();
			CopyTo(picture);
			Draw(player, window, GL_NEAREST, 0);
			// The picture on the screen should have the HUD too, and not the lines then.
			has_screen_picture = false;
		}
		return Finish(waiting_count);
	}

	bool Capture::Finish(int count)
	{
		{
			const Bindings bindings;
			gl.ActiveTexture(TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, picture.texture);
			// The picture in the corner is smaller, and without these it would flicker.
			gl.GenerateMipmap(GL_TEXTURE_2D);
		}
		return Read(count);
	}

	bool Capture::TakeScreen(const int new_window[4], const int new_size[2], int count)
	{
		if (!Prepare(new_window[2], new_window[3], new_size))
			return false;
		std::copy(new_window, new_window + 4, window);
		CopyTo(picture);
		if (small_picture.texture) {
			const Bindings bindings;
			gl.ActiveTexture(TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, picture.texture);
			gl.GenerateMipmap(GL_TEXTURE_2D);
		}
		return Read(count);
	}

	bool Capture::Read(int count)
	{
		const Bindings bindings;
		gl.ActiveTexture(TEXTURE0);
		// Fetch() makes room before this.
		if (waiting == BUFFERS)
			return Fail("a picture was lost");
		if (small_picture.texture) {
			const int rectangle[] = { 0, 0, size[0], size[1] };
			gl.BindFramebuffer(DRAW_FRAMEBUFFER, small_picture.framebuffer);
			// The linear one is sharper, but it skips pixels if the size is less than half.
			Draw(picture, rectangle, height > 2 * size[1] ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR, 0);
		}
		gl.BindFramebuffer(READ_FRAMEBUFFER, small_picture.texture ? small_picture.framebuffer : picture.framebuffer);
		gl.BindBuffer(PIXEL_PACK_BUFFER, buffers[next]);
		glPixelStorei(GL_PACK_ALIGNMENT, 4);
		glPixelStorei(GL_PACK_ROW_LENGTH, 0);
		glPixelStorei(GL_PACK_SKIP_ROWS, 0);
		glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
		glPixelStorei(GL_PACK_SWAP_BYTES, GL_FALSE);
		glReadPixels(0, 0, size[0], size[1], BGRA, GL_UNSIGNED_BYTE, nullptr);
		counts[next] = count;
		next = (next + 1) % BUFFERS;
		++waiting;
		return true;
	}

	void Capture::DrawPicture(const int rectangle[4], int border)
	{
		if (has_picture && context == CurrentContext())
			Draw(has_screen_picture ? screen_picture : picture, rectangle, GL_LINEAR_MIPMAP_LINEAR, border);
	}

	bool Capture::Fetch(std::vector<uint8_t>& pixels, int& count, bool flush)
	{
		if (waiting == 0 || (!flush && waiting < BUFFERS) || context != CurrentContext())
			return false;

		const int index = (next - waiting + BUFFERS) % BUFFERS;
		--waiting;
		const Bindings bindings;
		gl.BindBuffer(PIXEL_PACK_BUFFER, buffers[index]);
		const auto data = gl.MapBuffer(PIXEL_PACK_BUFFER, READ_ONLY);
		if (!data)
			return Fail("the graphics driver didn't give the picture");
		pixels.resize(static_cast<size_t>(size[0]) * size[1] * 4);
		std::memcpy(pixels.data(), data, pixels.size());
		gl.UnmapBuffer(PIXEL_PACK_BUFFER);
		count = counts[index];
		return true;
	}
}
