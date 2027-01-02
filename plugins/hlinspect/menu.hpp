// The window of the menu: tabs, lists, buttons, the mouse and typing. It works like the menu of the camera plugin. It knows
// nothing about the game or what's in the tabs, which is in pages.cpp. Keys are the engine's key numbers.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace hli
{
	struct Color
	{
		float r, g, b, a = 1;
	};

	struct Area
	{
		int x = 0, y = 0, width = 0, height = 0;

		bool Has(float px, float py) const { return px >= x && px < x + width && py >= y && py < y + height; }
	};

	struct Canvas
	{
		virtual ~Canvas() = default;
		// The radius of the corners is 0, 4, 7 or 8. Only the canvas of the menu has round ones.
		virtual void Fill(const Area& area, const Color& color, int radius = 0) = 0;
		virtual void Text(int x, int y, const std::string& text, const Color& color, bool bold = false) = 0;
		virtual int TextWidth(const std::string& text, bool bold = false) = 0;
		// These are only needed for the menu.
		virtual void Border(const Area&, const Color&, int) {}
		// For the key on a button.
		virtual void SmallText(int x, int y, const std::string& text, const Color& color) { Text(x, y, text, color); }
		virtual int SmallTextWidth(const std::string& text) { return TextWidth(text); }
		virtual void Circle(int, int, int, const Color&) {}
		virtual void CloseIcon(const Area&, const Color&) {}

		// The height of a row of the menu.
		int width = 640, height = 480, line = 16, row = 26;
		// The menu stays below this, where the bar for switching menus is.
		int top = 0;
	};

	// The colors of the shared menu look. The first ones are the player's, and the menu reads them each time it's drawn.
	inline Color BACKGROUND{ 0.063f, 0.067f, 0.078f, 0.96f }, TITLE{ 0.137f, 0.149f, 0.169f }, CONTROL{ 0.188f, 0.204f, 0.227f },
		WHITE{ 0.957f, 0.957f, 0.949f }, GRAY{ 0.745f, 0.769f, 0.796f }, ACCENT{ 1, 0.69f, 0.102f }, BORDER{ 0.337f, 0.357f, 0.38f },
		DIVIDER{ 0.208f, 0.22f, 0.239f };
	// Made from the player's colors in the same way as in the Plugins menu, when the menu is drawn.
	inline Color HOVER{ 0.125f, 0.135f, 0.153f }, BUTTON_HOVER{ 0.28f, 0.3f, 0.32f }, SELECTED{ 0.28f, 0.21f, 0.086f },
		TAB{ 0.22f, 0.17f, 0.082f }, CATEGORY{ 0.204f, 0.163f, 0.089f };
	// These aren't in the player's look.
	inline const Color ON_ACCENT{ 0.067f, 0.071f, 0.078f }, SWITCH_OFF{ 0.38f, 0.408f, 0.447f }, DISABLED{ 0.43f, 0.45f, 0.48f },
		GREEN{ 0.43f, 0.86f, 0.43f }, DARK{ 0, 0, 0, 0.5f };

	// What a key can do. The ones from PICK on are also buttons.
	enum class Action { NONE, POINTER, OPEN, NEXT_TAB, SEARCH, OPTIONS, PICK, TRACK, TRACK_TYPE, RENAME, TRACK_ALL, STOP_ALL, HIDE, KEEP_POINTER, COUNT };

	struct Row
	{
		enum class Kind { VALUE, HEADER, FACT, SLIDER, KEY } kind = Kind::VALUE;
		std::string text, value, help;
		const Color* color = &WHITE;
		const Color* value_color = &WHITE;
		bool available = true; // Otherwise it's gray, because it does nothing now.
		bool selected = false;
		bool follows = false; // Moving to it with the arrows selects it.
		bool toggle = false, on = false; // Shows a switch instead of the value.

		// A left click, or a right click if there are no choices. The second one goes back.
		std::function<void(bool forward)> change = {};
		// Makes the value a button of its own, with its own help.
		std::function<void()> press = {};
		std::string press_help = {};
		// What a right click shows.
		struct Choice
		{
			std::string text;
			std::function<void()> run;
		};
		std::vector<Choice> choices = {};
		std::function<void(const std::string&)> types = {}; // A click lets the player type this.
		std::string typed_first = {};

		float number = 0, min = 0, max = 1, step = 1; // For sliders.
		std::function<void(float)> set = {};
		Action action = Action::NONE; // For keys.
	};
	using Lists = std::vector<std::vector<Row>>; // Next to each other.

	class MenuHost
	{
	public:
		virtual ~MenuHost() = default;
		virtual std::vector<std::string> Tabs() = 0;
		virtual Lists Rows(int tab) = 0;

		virtual bool Enabled(Action button) = 0;
		virtual bool IsOn(Action button) = 0;
		virtual std::string Run(Action button) = 0; // Returns what to tell the player.

		// These are remembered. An empty text is what they are at first.
		virtual std::string Keys() = 0;
		virtual void SetKeys(const std::string& keys) = 0;
		virtual std::string Position() = 0;
		virtual void SetPosition(const std::string& position) = 0;
		virtual std::string Size() = 0;
		virtual void SetSize(const std::string& size) = 0;

		// The keys that always move the player.
		virtual std::vector<std::string> PlayerKeys() = 0;
		// Whether the keys of the buttons only work while the player holds the one for the pointer.
		virtual bool KeysNeedPointer() = 0;
		// Whether the key for the pointer turns it on and off, instead of holding it.
		virtual bool KeepsPointer() = 0;
		virtual double Time() = 0; // Real seconds.
	};

	// The name that the console has for it, or an empty text.
	std::string KeyName(int key);
	// These always do the same in the menu, such as the arrows and the mouse wheel.
	bool IsFixed(int key);
	bool SameName(const std::string& a, const std::string& b);
	const char* ActionName(Action action);
	const char* ActionHelp(Action action);
	std::string Fit(Canvas& canvas, std::string text, int width);

	class Menu
	{
	public:
		explicit Menu(MenuHost& host) : host(host) {}

		void Open();
		void Close();
		bool IsOpen() const { return open; }
		int Tab() const { return tab; }
		void ShowTab(int new_tab);
		// Both lists of this tab start at the top again, or only the second one.
		void ScrollToTop(bool only_second);
		// Where the selected row is, in the first list.
		void ShowSelected();
		void Tell(const std::string& text);
		void SetScreen(int width, int height);

		// Whether the player uses the pointer now.
		void Point(bool on);
		void PutPointer(float x, float y);
		// Where the shared pointer is now.
		void MoveTo(float x, float y);
		void PointerPlace(float& x, float& y) const { x = mouse_x; y = mouse_y; }
		// The pointer is on the screen, but not on the menu.
		bool PointsBeside() const;

		std::string KeyOf(Action action);
		void SetKey(Action action, const std::string& key);
		bool HasPointerKey() { return !KeyOf(Action::POINTER).empty(); }
		bool IsPointerKey(int key) { return Is(key, Action::POINTER); }
		bool Is(int key, Action action);

		bool Typing() const { return typing.done || searching || ChoosingKey(); }
		bool ChoosingKey() const { return choosing != Action::NONE; }
		void TypeText(const std::string& text);
		// The player types this in the row with this name.
		void Type(const Row& row);
		// Set when the system tells what the player types, with their keyboard layout. Then keys don't type.
		bool system_typing = false;

		void KeyDown(int key, bool shift);
		void KeyUp(int key);
		// Returns false if there's nothing for the right mouse button under the pointer.
		bool RightClick();
		// Whether the menu has something for this key.
		bool Uses(int key);

		void Draw(Canvas& canvas);

	private:
		MenuHost& host;
		bool open = false;
		int tab = 0, tab_before_options = 0;
		float mouse_x = -1, mouse_y = -1;
		bool pointing = false;

		// From the last time it was drawn.
		Area panel, dropdown_area;
		int screen_width = 640, screen_height = 480, screen_top = 0, row_height = 22, other_height = 0;
		struct Spot
		{
			Area area;
			std::function<void()> click;
			std::string help;
		};
		std::vector<Spot> spots;
		struct List
		{
			Area area;
			std::vector<Row> rows;
			int count = 0; // Rows that fit.
			int first = 0;
			int focus = -1;

			void Scroll(int new_first);
			void Show(int row);
			Area Bar() const;
			int RowAt(float x, float y, int row_height) const; // Or -1.
			Area RowArea(int row, int row_height) const;
			Area SliderArea(int row, int row_height) const;
		};
		std::vector<List> lists; // What the player sees now.
		std::map<int, std::vector<List>> kept; // The same for the other tabs, for their scrolling.

		int focused_list = 0;
		bool focus_shown = false; // The player uses the arrows.

		enum class Drag { NONE, MOVE, SIZE, BAR, SLIDER } drag = Drag::NONE;
		int drag_edges = 0, drag_list = 0, drag_row = 0;
		float drag_x = 0, drag_y = 0; // Where it was grabbed.
		Area drag_start;

		struct
		{
			std::string row, text;
			std::function<void(const std::string&)> done;
		} typing;
		bool searching = false;
		std::string query;
		Action choosing = Action::NONE; // The player presses a new key for this.
		double escape_since = -1;
		std::vector<Row::Choice> choices;
		float choices_x = 0, choices_y = 0;
		std::string message;
		double message_time = -100;

		void StopInput();
		void Do(Action action);
		void Click();
		void ClickRow(const Row& row, bool forward);
		void ChangeFocused(int direction, bool enter);
		void MoveFocus(int rows);
		void Slide();
		void GoTo(int new_tab, int list, int row);
		void ReadLists();
		Lists Results();
		void ChooseKey(int key);
		int EdgesAtPointer() const;
		void Resize();
		std::string Hint() const;
		std::string KeyText(Action action);

		void Place(Canvas& canvas, int buttons_height);
		void DrawList(Canvas& canvas, size_t number);
		void DrawRow(Canvas& canvas, const Row& row, const Area& area, bool hovered, bool focused);
		void DrawButton(Canvas& canvas, const Area& area, Action action, bool important = false);
		void DrawChoices(Canvas& canvas);
	};

	extern Menu menu;
}
