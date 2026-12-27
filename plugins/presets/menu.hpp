#pragma once

#include <string>
#include <vector>

namespace presets
{
	struct Color
	{
		float r, g, b, a = 1;
	};

	struct Area
	{
		int x = 0, y = 0, width = 0, height = 0;

		bool Has(float px, float py) const;
	};

	struct Canvas
	{
		virtual ~Canvas() = default;
		virtual void Fill(const Area& area, const Color& color) = 0;
		virtual void Text(int x, int y, const std::string& text, const Color& color) = 0;
		virtual int TextWidth(const std::string& text) = 0;

		int width = 640, height = 480, line = 16;
	};

	// What the menu does. The functions return what to tell the player.
	struct Actions
	{
		struct Result
		{
			bool ok;
			std::string text;
		};

		virtual ~Actions() = default;
		virtual std::vector<std::string> Names() = 0;
		virtual std::string Describe(const std::string& name) = 0;
		virtual bool CanUndo() = 0;
		// Whether the settings come from this preset, and will be loaded again when the game starts.
		virtual bool LoadedLast(const std::string& name) = 0;
		virtual bool Restores() = 0;
		virtual void SetRestores(bool restores) = 0;
		virtual Result Load(const std::string& name) = 0;
		virtual Result Undo() = 0;
		// The parts are bits, see Part in presets.hpp.
		virtual unsigned Parts(const std::string& name) = 0;
		virtual Result Save(const std::string& name, unsigned parts) = 0;
		virtual Result Rename(const std::string& from, const std::string& to) = 0;
		virtual Result Delete(const std::string& name) = 0;
	};

	// The menu without the game. Keys are the engine's key numbers.
	class Menu
	{
	public:
		explicit Menu(Actions& actions);

		void Open();
		void Close();
		bool IsOpen() const { return open; }
		// Letters are for the name now.
		bool Typing() const { return mode == Mode::NEW || mode == Mode::RENAME; }

		void KeyDown(int key, bool shift);
		void MoveMouse(float x, float y);
		// Reads the presets again.
		void Refresh();
		// Shows this and reads the presets again.
		void Tell(const Actions::Result& result);
		void Draw(Canvas& canvas);

	private:
		enum class Mode { LIST, NEW, RENAME, UPDATE, REMOVE };
		enum class Action { NONE, LOAD, NEW, UPDATE, RENAME, REMOVE, UNDO, RESTORE, CLOSE, OK, CANCEL, PART };

		struct Button
		{
			Action action;
			Area area;
			int part;
		};

		const std::string* Selected() const;
		bool Enabled(Action action);
		void Run(Action action);
		void Confirm();
		bool Saving() const { return mode == Mode::NEW || mode == Mode::UPDATE; }
		void Select(const std::string& name);
		void Move(int rows);
		void Click();
		void DrawButton(Canvas& canvas, const Area& area, Action action, const std::string& text, const std::string& key);
		void DrawNames(Canvas& canvas);
		void DrawParts(Canvas& canvas);
		void DrawPointer(Canvas& canvas);

		Actions& actions;
		bool open = false;
		Mode mode = Mode::LIST;
		std::vector<std::string> names;
		int selected = 0, first = 0;
		std::string typed;
		unsigned parts = 0;
		std::string description;
		Actions::Result message{ true, "" };

		// Where things were in the last frame.
		std::vector<Button> buttons;
		Area list;
		int row_height = 1, rows = 1;
		int screen_width = 0, screen_height = 0;
		float mouse_x = -1, mouse_y = -1;
	};
}
