#pragma once

#include <string>
#include <vector>

namespace camera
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

	// Something to change in the menu.
	struct Setting
	{
		std::string name, text; // The text is its value.
		float value = 0, min = 0, max = 1, step = 1;
		bool slider = true; // Otherwise a click goes to the next value.
	};

	enum class MenuPage { CAMERA, OPTIONS, KEYS, DEMOS };
	enum class MenuDemo { NONE, PLAYING, PAUSED };
	enum class MenuAction { ADD, PLACE, CONTROL, RENAME, SAVE_ALL, LOAD_ALL, DEFAULTS, MAKE_DEFAULT, RECORD, REMOVE,
		SWITCH, LOCK, PICTURE,
		RECORD_DEMO, DEMO_BACK, DEMO_PAUSE, DEMO_FORWARD, DEMOS, PAGE, CLOSE };

	// What the menu does. The functions with a text return what to tell the player.
	struct MenuActions
	{
		virtual ~MenuActions() = default;
		virtual std::vector<std::string> Cameras() = 0;
		virtual int Selected() = 0;
		virtual void Select(int camera) = 0;
		// For the page of the camera, there are none without a camera. The menu has its own ones for the keys.
		virtual std::vector<Setting> Settings(MenuPage page) = 0;
		virtual std::string Set(MenuPage page, int setting, float value) = 0;
		virtual bool Recording() = 0;
		virtual bool RecordingDemo() = 0;
		virtual bool Locked() = 0; // The selected camera.
		virtual bool ShowsPicture() = 0;
		virtual MenuDemo Demo() = 0;
		// Everything except for DEMOS, PAGE, CLOSE and RENAME.
		virtual std::string Run(MenuAction action) = 0;
		virtual std::string Rename(const std::string& name) = 0;
		virtual size_t LongestName() = 0;
		// The changed keys of the menu, such as "add=A place=F3".
		virtual std::string Keys() = 0;
		virtual void SetKeys(const std::string& keys) = 0;
		// The key that opens the menu, or an empty text.
		virtual std::string OpenKey() = 0;
		virtual void SetOpenKey(const std::string& key) = 0;
		// Where the player moved the menu: two numbers from 0 to 1, or an empty text.
		virtual std::string Position() = 0;
		virtual void SetPosition(const std::string& position) = 0;
	};

	// The name of a key in the console, or an empty text if it can't be bound.
	std::string KeyName(int key);

	// The menu without the game. Keys are the engine's key numbers.
	class Menu
	{
	public:
		explicit Menu(MenuActions& actions);

		void Open();
		void Close();
		bool IsOpen() const { return open; }
		// All keys are for a name now, or for choosing a key.
		bool Typing() const { return typing || changed_key >= 0; }

		void KeyDown(int key, bool shift);
		void KeyUp(int key);
		void MoveMouse(float x, float y);
		// It stays away from the camera's picture if there's room.
		void Draw(Canvas& canvas, const Area* picture);

	private:
		struct Button
		{
			MenuAction action;
			Area area;
		};

		struct Row
		{
			int setting;
			Area area, slider;
		};

		bool Enabled(MenuAction action);
		void Run(MenuAction action);
		void Refresh();
		void ReadKeys();
		void ChangeKey(int key);
		void Confirm();
		void SelectCamera(int camera);
		void SelectSetting(int setting);
		void Step(int setting, int direction);
		// To where the pointer is.
		void Drag();
		void MovePanel();
		void Click();
		void Wheel(int direction);
		void DrawCameras(Canvas& canvas);
		void DrawSettings(Canvas& canvas);
		void DrawButtons(Canvas& canvas, Area area);
		void DrawPointer(Canvas& canvas);

		MenuActions& actions;
		bool open = false, typing = false;
		MenuPage page = MenuPage::CAMERA;
		std::vector<std::string> cameras;
		std::vector<Setting> settings;
		int camera = 0, setting = 0;
		int first_camera = 0, first_setting = 0;
		static constexpr int ACTION_COUNT = 20;
		int keys[ACTION_COUNT] = {}; // For each action.
		int changed_key = -1; // The row of the key that gets chosen now. The last one is for opening the menu.
		int dragged = -1; // The setting whose slider moves with the pointer.
		std::string typed, message;
		bool moved = false; // The player chose where the menu is, as a part of the room on the screen.
		float panel_x = 0, panel_y = 0;
		bool moving = false; // They do that now, and this is where the pointer holds it.
		float hold_x = 0, hold_y = 0;

		// Where things were in the last frame.
		std::vector<Button> buttons;
		std::vector<Row> rows;
		Area panel, title, camera_area, setting_area;
		int row_height = 1, visible_rows = 1;
		int screen_width = 0, screen_height = 0;
		float mouse_x = -1, mouse_y = -1;
	};

	// The game's own function for this can't draw dark colors.
	void FillRectangle(const Area& area, const Color& color);
}
