#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "demos.hpp"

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
		// For the list of demos, instead of the value.
		std::vector<std::string> columns;
		enum class Folder { NO, CLOSED, OPEN } folder = Folder::NO;
		std::string help; // Shown below the buttons if there's no message.
		bool heading = false; // Only the name, for the rows below it.
	};

	// How far the demo is that plays now, in seconds.
	struct Timeline
	{
		struct Level
		{
			double start;
			std::string map;
		};

		double position = 0, length = 0; // The length is 0 if there's nothing to show.
		std::vector<Level> levels;
	};

	// Where the player put a detached button.
	struct Spot
	{
		bool placed = false, hidden = false;
		float x = 0, y = 0; // Parts of the room on the screen.
	};

	// How the detached buttons are on the screen.
	enum class ButtonLayout { BLOCK, // All together, and the player can move them.
		GROUPS, // Those of the tab and those that every tab has. They snap to each other and to the screen.
		SINGLE, // Every button has its own place.
		FIXED }; // The same groups, at places from the options.
	constexpr int LAYOUT_COUNT = 4;

	enum class MenuTab { CAMERAS, PATH, DEMOS, OPTIONS };
	constexpr int TAB_COUNT = 4;
	// For the key that opens the menu like it was the last time.
	constexpr MenuTab LAST_TAB = static_cast<MenuTab>(TAB_COUNT);
	enum class MenuPage { MAIN,
		KINDS, // What kind of camera to add.
		AUTO, // When the next camera gets selected.
		// The tab for options only has these, with a list of them at the side.
		CAMERA_OPTIONS, NEW_CAMERA_OPTIONS, PATH_OPTIONS, DEMO_OPTIONS, MENU_OPTIONS, KEYS };
	enum class MenuAction { NONE, TAB, OPTIONS, CLOSE,
		DETACH, // Moves the buttons out of the menu, or back.
		DETACH_CONTROLS, // The same for the ones that every tab has.
		POINTER, // For its key, which the player holds in the game to click the detached buttons.
		SEARCH,
		SETTINGS, // Back to the main page.
		// For cameras.
		ADD, PLACE, CONTROL, TURN, SWITCH, RENAME, REMOVE, LOCK, PICTURE, SAVE_ALL, LOAD_ALL, DEFAULTS, MAKE_DEFAULT, RECORD, HIDE_HUD, NEXT, AUTO, MOMENT,
		AUTO_DEFAULTS, AUTO_MAKE_DEFAULT, // The same buttons as above on the page for switching.
		SCROLL, // For its key, which the player holds in the game while they turn the mouse wheel.
		// For the path of a camera.
		PATH_ADD, PATH_SET, PATH_REMOVE, PATH_PLAY, PATH_CLEAR,
		// For demos.
		PLAY, PLAY_FOLDER, PREVIOUS_DEMO, NEXT_DEMO, DEMO_PAUSE, DEMO_BACK, DEMO_FORWARD, RECORD_DEMO, WHOLE_LEVEL };

	// What the menu does. The functions with a text return what to tell the player.
	struct MenuActions
	{
		virtual ~MenuActions() = default;
		virtual std::vector<std::string> Cameras() = 0;
		virtual int Selected() = 0;
		virtual void Select(int camera) = 0;
		// The main pages have the settings of the selected camera, and the demos. The menu has the page with the keys
		// itself. The page with the kinds has a row for each one, and choosing it adds a camera.
		virtual std::vector<Setting> Settings(MenuTab tab, MenuPage page) = 0;
		// Changes a setting, and plays a demo.
		virtual std::string Set(MenuTab tab, MenuPage page, int setting, float value) = 0;
		// Plays all demos of a folder in the list, or a demo in the list and the ones after it in its folder.
		virtual std::string PlayFolder(int setting) = 0;
		// The ones in closed folders too.
		virtual std::vector<DemoFile> AllDemos() = 0;
		// Opens the folders of a demo. Returns its place in the list, or -1.
		virtual int ShowDemo(const std::string& name) = 0;
		// These are for everything that isn't about the menu itself, and not for PLAY. PLAY_FOLDER is for stopping it.
		virtual bool Enabled(MenuAction action) = 0;
		// If the button has another text now, or an empty one.
		virtual std::string Text(MenuAction action) = 0;
		// Not for RENAME.
		virtual std::string Run(MenuAction action) = 0;
		virtual DemoOrder Order() = 0;
		virtual void SetOrder(const DemoOrder& order) = 0;
		virtual Timeline DemoTimeline() = 0;
		virtual std::string MoveDemo(double position) = 0;
		virtual std::string Rename(const std::string& name) = 0;
		virtual size_t LongestName() = 0;
		// Saves the settings of the selected camera as a kind. Returns what's wrong, like Rename().
		virtual std::string SaveKind(const std::string& name) = 0;
		virtual std::string RemoveKind(int kind) = 0;
		// The changed keys of the menu, such as "add=A place=F3".
		virtual std::string Keys() = 0;
		virtual void SetKeys(const std::string& keys) = 0;
		// Whether they also work while the menu is closed.
		virtual bool KeysInGame() = 0;
		virtual void SetKeysInGame(bool on) = 0;
		// The key that opens the menu with this tab, or an empty text. It can be LAST_TAB.
		virtual std::string OpenKey(MenuTab tab) = 0;
		// An empty text removes it.
		virtual void SetOpenKey(MenuTab tab, const std::string& key) = 0;
		// Where the player moved the menu: two numbers from 0 to 1, or an empty text.
		virtual std::string Position() = 0;
		virtual void SetPosition(const std::string& position) = 0;
		// The same for the detached buttons. With an empty text, they're in the menu.
		virtual std::string ButtonsPosition() = 0;
		virtual void SetButtonsPosition(const std::string& position) = 0;
		// For the ones that every tab has. It only counts if they're a group of their own.
		virtual std::string ControlsPosition() = 0;
		virtual void SetControlsPosition(const std::string& position) = 0;
		virtual ButtonLayout Layout() = 0;
		virtual void SetLayout(ButtonLayout layout) = 0;
		// How many buttons a group has in a row.
		virtual int Columns(bool controls) = 0;
		virtual void SetColumns(bool controls, int columns) = 0;
		// Where a group is with fixed places, from 0 at the top left to 8 at the bottom right.
		virtual int FixedPlace(bool controls) = 0;
		// Where the single buttons are, see ReadSpots().
		virtual std::string Spots() = 0;
		virtual void SetSpots(const std::string& spots) = 0;
		// Of the background, from 0 to 1.
		virtual float MenuTransparency() = 0;
		virtual float ButtonsTransparency() = 0;
		// The names of keys that don't work for the buttons now, because the player needs them in the game.
		virtual std::vector<std::string> PlayerKeys() = 0;
		// For a click on a detached button while the menu is closed. It can open the menu.
		virtual void RunInGame(MenuAction action) = 0;
		// In real seconds.
		virtual double Time() = 0;
	};

	// The name of a key in the console, or an empty text if it can't be bound.
	std::string KeyName(int key);
	// These always do the same in the menu, such as the arrows and the mouse wheel.
	bool IsFixed(int key);

	// The menu without the game. Keys are the engine's key numbers.
	class Menu
	{
	public:
		explicit Menu(MenuActions& actions);

		// With the same tab as the last time.
		void Open();
		void Close();
		MenuTab Tab() const { return tab; }
		void ShowTab(MenuTab tab);
		// After Open(), for the tab and the page that it had when it was closed the last time.
		void OpenLast();
		// For a button that needs the menu, if its key was pressed while the menu was closed. After a new camera it closes again.
		void OpenFor(MenuAction action);
		// What a key does while the menu is closed.
		MenuAction GameAction(int key, bool demo);
		bool IsScrollKey(int key);
		// The detached buttons stay on the screen while the menu is closed.
		bool Detached();
		// Whether these have the buttons of the tab.
		bool TabDetached();
		// These return what to tell the player.
		std::string Detach();
		std::string DetachControls();
		// What is detached stays that way.
		std::string ChooseLayout(ButtonLayout layout);
		std::string ResetPositions();
		// Where the buttons were in the last frame, or an empty area if they aren't detached. If there's more than one part, it's the first.
		Area Buttons() const { return pieces.empty() ? Area() : pieces.front().area; }
		// What a key does there while the menu is closed. The other keys are for GameAction().
		MenuAction DetachedAction(int key, bool demo);
		bool IsPointerKey(int key);
		// If the player chose one, the menu only gets the mouse and the keys while it's held. The game has them before that.
		bool HasPointerKey();
		// The player holds it, or lets go of it.
		void Point(bool on);
		// Whether this key does something in the open menu now.
		bool Uses(int key);
		bool IsOpen() const { return open; }
		// All keys are for a name now, or for choosing a key.
		bool Typing() const { return typing || searching || changed_key >= 0; }
		bool ChoosingKey() const { return changed_key >= 0; }
		// Also if the player holds something with the mouse.
		bool Busy() const { return Typing() || dragged >= 0 || moving || moving_buttons || scrolled; }

		void KeyDown(int key, bool shift);
		void KeyUp(int key);
		void MoveMouse(float x, float y);
		// While the menu is closed, this only draws the detached buttons.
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

		// A list that can be longer than the menu, with what's necessary for its scroll bar.
		struct List
		{
			int first = 0, count = 0, rows = 1;
			Area area, bar; // The bar is empty if everything fits.

			void Scroll(int new_first);
			// The part of the list where the bar can be.
			Area Track() const;
		};

		// Something that the search found.
		struct Result
		{
			enum { HEADING, BUTTON, SETTING, DEMO, FOLDER } what;
			std::string name, where, key;
			MenuTab tab = MenuTab::CAMERAS;
			MenuPage page = MenuPage::MAIN;
			MenuAction action = MenuAction::NONE;
			int setting = 0;
			std::string text = {}; // How it's in the list, for demos and folders.
		};

		// A part of the detached buttons.
		struct Piece
		{
			enum { BLOCK, TAB, CONTROLS, BAR, BUTTON } what;
			std::string name; // For its place.
			Area area;
			int columns = 1;
			int next_columns = 1; // For another shape.
			MenuAction action = MenuAction::NONE; // For a single button.
		};

		// The small buttons on these.
		struct Tool
		{
			enum { ATTACH, ATTACH_CONTROLS, SHAPE, SHAPE_CONTROLS, EDIT, RESET } what;
			std::string text;
			Area area = {};
		};

		bool Enabled(MenuAction action);
		void Run(MenuAction action);
		void Search();
		void FindFeatures(std::vector<Result>& all);
		void FindOptions(std::vector<Result>& all);
		void FindKeys(std::vector<Result>& all);
		void FindDemos(std::vector<Result>& all);
		void AddSettings(std::vector<Result>& all, MenuTab where, MenuPage from, const std::string& name);
		// What fits to the typed words, with the best ones first.
		std::vector<Result> Matches(const std::vector<Result>& all) const;
		void AddResults(const std::string& heading, const std::vector<Result>& all);
		// Adds the demos inside a folder, whose name ends with a slash, or all of them. The ones in its folders come after its own.
		void AddFolder(std::vector<Result>& list, const std::vector<Result>& inside, const std::string& folder, int depth) const;
		void ToggleFolder(int result);
		void ChooseResult(int result);
		void EndSearch();
		void SearchKey(int key, bool shift);
		void SelectResult(int result);
		// Shows where it is in the menu.
		void GoTo(Result result);
		void DrawSearch(Canvas& canvas, const Area& area);
		void DrawResults(Canvas& canvas, const Area& area);
		void Refresh();
		void ReadButtonsPosition();
		std::string AfterDetaching();
		void ReadKeys();
		int Key(MenuTab tab, MenuAction action) const;
		int PointerKey() const { return Key(MenuTab::CAMERAS, MenuAction::POINTER); }
		// Whether the mouse and the keys are for the menu or the detached buttons now.
		bool Active() const { return pointing || (open && !PointerKey()); }
		MenuAction FindAction(int key) const;
		void ChangeKey(int key);
		void RemoveKey();
		// Actions that have this key get the old one. Returns the button that has no key after that, if there is one.
		std::string SetKey(const std::string& name, int old, int key);
		// The tab that already opens with this key, or an empty text.
		std::string OpensTab(const std::string& key);
		std::string OpenKeyName(MenuTab tab);
		void ShowPage(MenuPage page);
		// The one with the demos doesn't have values, and clicks start or open something.
		bool ShowsDemos() const { return open && tab == MenuTab::DEMOS; }
		// What the list at the side has: the cameras, or the pages of the tab for options.
		std::vector<std::string> Names() const;
		int SelectedName() const;
		void SelectName(int name);
		struct KeyRow;
		void AddKeyRows(std::vector<Setting>& settings, std::vector<KeyRow>& key_rows);
		void Confirm();
		void SelectCamera(int camera);
		void SelectSetting(int setting);
		void Step(int setting, int direction);
		// To where the pointer is.
		void Drag();
		void MovePanel();
		void MoveButtons();
		void SaveButtons();
		void MoveBar();
		void Click();
		// Returns false if the pointer isn't there.
		bool ClickDetached();
		void UseTool(const Tool& tool);
		// The one under the pointer, or nullptr.
		const Piece* PointedPiece() const;
		void Wheel(int direction);
		void DrawTabs(Canvas& canvas, const Area& area);
		void DrawBar(Canvas& canvas, List& list);
		void DrawNames(Canvas& canvas);
		// Returns where the columns start.
		std::vector<int> DrawDemo(Canvas& canvas, const Setting& demo, const Area& area, const Color& name, const Color& columns);
		// A click on one sorts the list.
		void DrawHeadings(Canvas& canvas, const Area& area);
		void DrawSettings(Canvas& canvas);
		// The tab for options has no buttons of its own, so the detached ones are still those of the tab before it.
		MenuTab ButtonTab() const { return tab == MenuTab::OPTIONS ? tab_before_options : tab; }
		std::vector<MenuAction> ShownButtons() const;
		void DrawButton(Canvas& canvas, MenuAction action, const Area& place, std::vector<Button>& drawn);
		// Returns the height.
		int DrawGrid(Canvas& canvas, const std::vector<MenuAction>& some, const Area& area, int columns, std::vector<Button>& drawn);
		// The ones in the menu.
		void DrawButtons(Canvas& canvas, const Area& area);
		// For moving the buttons out of the menu. Returns the width.
		int DrawDetach(Canvas& canvas, int right, int y);
		int ButtonsWidth(Canvas& canvas) const;
		// Its size, with this many columns or what fits.
		Piece Group(Canvas& canvas, bool controls, int columns) const;
		std::vector<Tool> Tools(const Piece& piece) const;
		int ToolsWidth(Canvas& canvas, const Piece& piece) const;
		int TabsWidth(Canvas& canvas) const;
		void PlaceDetached(Canvas& canvas);
		void PlaceSingle(Canvas& canvas, const Area& block);
		void DrawDetached(Canvas& canvas);
		void DrawPiece(Canvas& canvas, const Piece& piece);
		void DrawTools(Canvas& canvas, const Piece& piece, int right, int y);
		// Away from the detached buttons and the camera's picture, as far as there's room.
		void FindRoom(const Canvas& canvas, const Area* picture);
		std::string ButtonText(MenuAction action);
		std::string ButtonKey(MenuAction action) const;
		// The time in the demo where the pointer is.
		double PointedTime() const;
		void DrawTimeline(Canvas& canvas, const Area& area);
		void DrawPointer(Canvas& canvas);

		MenuActions& actions;
		bool open = false, typing = false;
		bool naming_kind = false; // The typed name is for a kind of camera, and not for the selected one.
		bool opened_for_adding = false;
		MenuTab tab = MenuTab::CAMERAS;
		MenuTab tab_before_options = MenuTab::CAMERAS;
		MenuPage page = MenuPage::MAIN;
		MenuPage options_page = MenuPage::CAMERA_OPTIONS; // The last one.
		std::vector<std::string> cameras;
		std::vector<Setting> settings;
		int camera = 0, setting = 0;
		int shown_name = 0; // The selected one in the last frame.
		List name_list, setting_list;
		bool show_setting = false; // The list has to scroll to the selected one.
		struct { int setting = 0, first = 0; } left_at[TAB_COUNT]; // On the main pages.
		std::vector<int> keys[TAB_COUNT]; // For each action, or 0.
		std::map<std::string, std::string> chosen_keys; // The ones that the player changed.
		// What the rows on the page with the keys are for.
		struct KeyRow
		{
			enum { HEADING, IN_GAME, OPEN, ACTION, RESET } what;
			MenuTab tab;
			int action;
		};
		std::vector<KeyRow> key_rows;
		int changed_key = -1; // The row of the key that gets chosen now.
		double escape_since = -1; // The player holds Esc to remove that key.
		bool searching = false; // The keys are for the text to search for.
		std::string search;
		std::vector<Result> results;
		int found = 0; // The selected one of these.
		std::vector<Result> found_demos;
		std::set<std::string> closed_folders; // Only in the results.
		List result_list;
		MenuAction marked = MenuAction::NONE; // The button that the player searched for.
		int dragged = -1; // The setting whose slider moves with the pointer.
		std::string typed, message;
		bool moved = false; // The player chose where the menu is, as a part of the room on the screen.
		float panel_x = 0, panel_y = 0;
		MenuTab last_tab = MenuTab::CAMERAS; // When the menu was closed.
		MenuPage last_page = MenuPage::MAIN;
		ButtonLayout layout = ButtonLayout::BLOCK;
		bool tab_detached = false, controls_detached = false; // The buttons have their own place, also as a part of the room.
		float buttons_x = -1, buttons_y = -1, controls_x = -1, controls_y = -1; // Less than 0 if they never had one.
		std::map<std::string, Spot> spots;
		bool editing = false; // The player moves and hides single buttons.
		std::string held_piece; // The one that moves.
		bool held_still = false; // The pointer didn't move since then.
		int line_x = -1, line_y = -1; // What it snapped to.
		bool moving = false, moving_buttons = false; // They do that now, and this is where the pointer holds it.
		float hold_x = 0, hold_y = 0;
		bool on_field = false; // It started on the search field, so without moving it's a click there.
		float field_x = 0, field_y = 0;
		bool seeking = false; // The mouse button is down on the timeline. The demo moves when it's up.
		List* scrolled = nullptr; // The one whose bar moves with the pointer.

		// Where things were in the last frame.
		std::vector<Button> buttons, detached_buttons;
		std::vector<Piece> pieces;
		std::vector<Tool> tools;
		std::vector<Row> rows;
		std::vector<Area> headings;
		Timeline timeline;
		Area timeline_area, timeline_track;
		Area panel, title, close, search_area, tabs[TAB_COUNT];
		Area detach, detach_controls, button_tabs[TAB_COUNT];
		std::vector<std::string> player_keys;
		bool pointing = false; // The player holds the key for that.
		int row_height = 1;
		int screen_width = 0, screen_height = 0;
		float mouse_x = -1, mouse_y = -1;
		bool points = false; // The mouse was used after the last key.
	};

	// The game's own function for this can't draw dark colors.
	void FillRectangle(const Area& area, const Color& color);

	struct Line
	{
		float x1, y1, x2, y2;
	};
	// From one corner to the other. Unlike areas, these can end in the middle of a pixel.
	void FillBox(const Line& corners, const Color& color);
	void DrawLines(const std::vector<Line>& lines, float width, const Color& color);
}
