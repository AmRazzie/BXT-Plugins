#pragma once

#include <functional>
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

	enum class Symbol;

	struct Canvas
	{
		virtual ~Canvas() = default;
		virtual void Fill(const Area& area, const Color& color) = 0;
		virtual void Text(int x, int y, const std::string& text, const Color& color) = 0;
		virtual int TextWidth(const std::string& text) = 0;
		// These are for the look that all menus of the plugin system share, see styled. Without it, they're plain.
		virtual void Box(const Area& area, const Color& color, int) { Fill(area, color); }
		virtual void Border(const Area&, const Color&, int) {}
		virtual void Heading(int x, int y, const std::string& text, const Color& color) { Text(x, y, text, color); }
		// Around this point.
		virtual void Dot(int, int, int, const Color&) {}
		// Returns false if it has no icon for this.
		virtual bool Icon(Symbol, const Area&, const Color&) { return false; }

		bool styled = false;
		bool own_pointer = true; // Otherwise the plugin system draws it.
		int top = 0; // The menu stays below this, as the bar for switching menus is there.

		int width = 640, height = 480, line = 16;
	};

	// Which settings the player sees. The search finds all of them.
	enum class Show { SIMPLE, // Always.
		ALL, // Not if the menu only shows the simple settings. The options always have them.
		SEARCH }; // It doesn't do anything now.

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
		// The part of its page that it belongs to, or an empty text. For cameras these are folders in the list, and the
		// tab for options has them at the side.
		std::string part = {};
		bool plays = false; // This demo plays now.
		bool info = false; // Only to read.
		std::string group = {}; // A part of a page in the options can have some that belong together. They get a header there.
		std::string path = {}; // Of this demo, with its folders. Empty for everything else.
		Show show = Show::SIMPLE;
		bool own = false; // A camera preset of the player, which can be removed.
		std::vector<std::string> choices = {}; // What the values are called, if they have names.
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

	// How the detached buttons are on the screen.
	enum class ButtonLayout { BLOCK, // All together, and the player can move them.
		GROUPS }; // Those of the tab and those that every tab has. They snap to each other and to the screen.
	constexpr int LAYOUT_COUNT = 2;

	// Instead of a position: next to the buttons of the tab, wherever these are.
	constexpr const char* BESIDE = "beside";

	// Buttons that the player put together. It's always pinned, unless it's hidden.
	struct OwnMenu
	{
		std::string name;
		bool shown = true;
		float x = 0.5f, y = 0.3f; // A part of the room on the screen.
		int columns = 1;
		std::vector<std::string> buttons; // The names of their actions.
	};

	enum class MenuTab { CAMERAS, PATH, DEMOS, SAVES, OPTIONS };
	constexpr int TAB_COUNT = 5;
	// For the key that opens the menu like it was the last time.
	constexpr MenuTab LAST_TAB = static_cast<MenuTab>(TAB_COUNT);
	enum class MenuPage { MAIN,
		KINDS, // What kind of camera to add.
		// The tab for options only has these, with a list of them at the side.
		NEW_CAMERA_OPTIONS, CAMERA_OPTIONS, PATH_OPTIONS, DEMO_OPTIONS, MENU_OPTIONS, KEYS };
	enum class MenuAction { NONE, TAB, OPTIONS, CLOSE,
		DETACH, // Moves the buttons out of the menu, or back.
		DETACH_CONTROLS, // The same for the ones that every tab has.
		DETACH_DEMOS, // For the small menu with the demos.
		POINTER, // For its key, which the player holds in the game to click the detached buttons.
		SEARCH,
		SIMPLE, // Shows all settings, or only the simple ones.
		GUIDE, // Starts the guide for the first start, or closes it.
		SETTINGS, // Back to the main page.
		// For cameras.
		FREECAM, ADD, PLACE, CONTROL, TURN, SWITCH, GRID, RENAME, REMOVE, LOCK, PICTURE, UNDO, DEFAULTS, MAKE_DEFAULT, RECORD, HIDE_HUD, NEXT,
		PREVIOUS,
		AUTO, // Only a key, which opens the settings for switching.
		MOMENT,
		SCROLL, // For its key, which the player holds in the game while they turn the mouse wheel.
		HOLD_TURN, // For its key, which the player holds in the menu while the mouse turns the camera.
		// For saves. The other tabs also have the first two, which show this tab.
		SAVE_NEW, LOAD_SAVE, SAVE_OVER, RENAME_SAVE, DELETE_SAVE, SAVES_FOLDER,
		// For the path of a camera.
		PATH_ADD, PATH_SET, PATH_REMOVE, PATH_PLAY, PATH_CLEAR,
		// For demos.
		PLAY, PLAY_FOLDER, PREVIOUS_DEMO, NEXT_DEMO, DEMO_PAUSE, DEMO_BACK, DEMO_FORWARD, DEMO_SLOWER, DEMO_SPEED, DEMO_FASTER, OPEN_FOLDER, RECORD_DEMO,
		RENAME_DEMO, DELETE_DEMO, // Only in the dropdown menu.
		HIDE_OWN, // For the pin of a menu that the player made.
		ADD_TO_OWN }; // The only button of one that has no others yet.

	constexpr bool IsForSaves(MenuAction action)
	{
		return action >= MenuAction::SAVE_NEW && action <= MenuAction::SAVES_FOLDER;
	}

	// The part with the settings for when the next camera gets selected.
	constexpr const char* SWITCHING_PART = "Automatic switching";

	// What the guide for the first start has to know.
	struct GuideFacts
	{
		int cameras = 0;
		bool follows = false; // The selected camera follows the player.
		bool flies = false, demo = false;
	};

	// What the menu does. The functions with a text return what to tell the player.
	struct MenuActions
	{
		virtual ~MenuActions() = default;
		virtual std::vector<std::string> Cameras() = 0;
		virtual int Selected() = 0;
		virtual void Select(int camera) = 0;
		// A click next to all menus, such as on a view of the grid.
		virtual void ClickScreen(float, float) {}
		// The main pages have the settings of the selected camera, and the demos. The menu has the page with the keys
		// itself. The page with the kinds has a row for each one, and choosing it adds a camera.
		virtual std::vector<Setting> Settings(MenuTab tab, MenuPage page) = 0;
		// Whether only the ones that most people need are shown.
		virtual bool Simple() = 0;
		// Changes a setting, and plays a demo.
		virtual std::string Set(MenuTab tab, MenuPage page, int setting, float value) = 0;
		// Plays all demos of a folder in the list, or a demo in the list and the ones after it in its folder.
		virtual std::string PlayFolder(int setting) = 0;
		// The ones in closed folders too.
		virtual std::vector<DemoFile> AllDemos() = 0;
		// The files are read again for the next Settings().
		virtual void ReadDemos() = 0;
		// Opens the folders of a demo. Returns its place in the list, or -1.
		virtual int ShowDemo(const std::string& name) = 0;
		// These are for everything that isn't about the menu itself, and not for PLAY. PLAY_FOLDER is for stopping it.
		virtual bool Enabled(MenuAction action) = 0;
		// If the button has another text now, or an empty one.
		virtual std::string Text(MenuAction action) = 0;
		// For buttons with a symbol: the demo is paused, one gets recorded, or a whole folder plays.
		virtual bool IsOn(MenuAction action) = 0;
		// Not for RENAME.
		virtual std::string Run(MenuAction action) = 0;
		// Whether the last thing only asked for another click to be sure. After that, it's false.
		virtual bool Asked() = 0;
		// Both get the path of a demo. The first one returns what's wrong, like Rename().
		virtual std::string RenameDemo(const std::string& path, const std::string& name) = 0;
		virtual std::string DeleteDemo(const std::string& path) = 0;
		// The lock next to a camera in the list, and a click on it. The result is a message.
		enum class Lock { IMPOSSIBLE, OPEN, LOCKED };
		virtual Lock LockOf(int camera) = 0;
		virtual std::string ToggleLock(int camera) = 0;
		// The rows of the tree with the saves, and the selected one or -1. A click on a folder opens or closes it.
		virtual std::vector<std::string> SaveNames() = 0;
		virtual int SelectedSaveName() = 0;
		virtual void ClickSave(int name) = 0;
		virtual void MoveSave(int direction) = 0;
		virtual std::string NameOfSave() = 0; // The selected one.
		// What the player can save the cameras for now, and saving them for one of these. The functions with a name return
		// what's wrong, like Rename().
		virtual std::vector<std::string> SaveChoices() = 0;
		virtual std::string SaveNew(int choice, const std::string& name) = 0;
		// What's there already when the player types the name for one of these.
		virtual std::string DefaultSaveName(int choice) = 0;
		virtual std::string RenameSave(const std::string& name) = 0;
		virtual DemoOrder Order() = 0;
		virtual void SetOrder(const DemoOrder& order) = 0;
		virtual Timeline DemoTimeline() = 0;
		virtual std::string MoveDemo(double position) = 0;
		// How fast demos can play, and how fast they do that now.
		virtual std::vector<float> DemoSpeeds() = 0;
		virtual float DemoSpeed() = 0;
		virtual void SetDemoSpeed(float speed) = 0;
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
		// Whether the player has to hold the key for the pointer, if there's one, to use the other keys. Not in demos.
		virtual bool KeysNeedPointer() { return true; }
		virtual void SetKeysInGame(bool on) = 0;
		// The key that opens the menu with this tab, or an empty text. It can be LAST_TAB.
		virtual std::string OpenKey(MenuTab tab) = 0;
		// An empty text removes it.
		virtual void SetOpenKey(MenuTab tab, const std::string& key) = 0;
		// What the player answered when ffmpeg was missing.
		enum class Ffmpeg { PAGE, FOLDER, NEVER };
		virtual std::string AnswerFfmpeg(Ffmpeg answer) = 0;
		// Where the player moved the menu: two numbers from 0 to 1, or an empty text.
		virtual std::string Position() = 0;
		virtual void SetPosition(const std::string& position) = 0;
		// The same for the detached buttons. With an empty text, they're in the menu.
		virtual std::string ButtonsPosition() = 0;
		virtual void SetButtonsPosition(const std::string& position) = 0;
		// For the ones that every tab has. It only counts if they're a group of their own, and it can also be BESIDE.
		virtual std::string ControlsPosition() = 0;
		virtual void SetControlsPosition(const std::string& position) = 0;
		// The same for the small menu with the demos.
		virtual std::string DemosPosition() = 0;
		virtual void SetDemosPosition(const std::string& position) = 0;
		virtual ButtonLayout Layout() = 0;
		virtual void SetLayout(ButtonLayout layout) = 0;
		// How many buttons a group has in a row.
		virtual int Columns(bool controls) = 0;
		virtual void SetColumns(bool controls, int columns) = 0;
		// The order that the player chose, see ReadOrders().
		virtual std::string ButtonOrder() = 0;
		virtual void SetButtonOrder(const std::string& order) = 0;
		// The sizes that the player chose, see ReadSizes().
		virtual std::string Sizes() = 0;
		virtual void SetSizes(const std::string& sizes) = 0;
		// See ReadOwnMenus().
		virtual std::string OwnMenus() = 0;
		virtual void SetOwnMenus(const std::string& menus) = 0;
		// What is pinned, with all places and sizes. The functions return what's wrong, or an empty text.
		virtual std::vector<std::string> Presets() = 0;
		virtual std::string SavePreset(const std::string& name) = 0;
		virtual std::string LoadPreset(const std::string& name) = 0;
		virtual std::string RemovePreset(const std::string& name) = 0;
		// Of the background, from 0 to 1.
		virtual float MenuTransparency() = 0;
		virtual float ButtonsTransparency() = 0;
		// The names of keys that don't work for the buttons now, because the player needs them in the game.
		virtual std::vector<std::string> PlayerKeys() = 0;
		// For a click on a detached button while the menu is closed. It can open the menu.
		virtual void RunInGame(MenuAction action) = 0;
		// What a click did while the menu is closed.
		virtual void Tell(const std::string& text) = 0;
		// In real seconds.
		virtual double Time() = 0;
		// Where the player is in the guide: 0 before it asked, and -1 after it ended.
		virtual int GuideStep() = 0;
		virtual void SetGuideStep(int step) = 0;
		virtual GuideFacts ForGuide() = 0;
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
		// Only two tabs have normal buttons, so the detached ones are still those of the last one of these.
		MenuTab ButtonTab() const { return button_tab; }
		void ShowTab(MenuTab tab);
		// After Open(), for the tab and the page that it had when it was closed the last time.
		void OpenLast();
		// For a button that needs the menu, if its key was pressed while the menu was closed. After a new camera it closes again.
		void OpenFor(MenuAction action);
		// What a key does while the menu is closed.
		MenuAction GameAction(int key, bool demo);
		bool IsScrollKey(int key);
		// The detached buttons and the guide stay on the screen while the menu is closed.
		bool Detached();
		// Whether these have the buttons of the tab.
		bool TabDetached();
		// The small menu with the demos is on the screen too.
		bool DemosDetached();
		// The pointer is over that one, so the mouse wheel is for its list.
		bool PointsAtDemos() const;
		// Whether the player uses the pointer, but not for a menu. Then this is where it is.
		bool PointsBeside(float& x, float& y) const;
		// These return what to tell the player.
		std::string Detach();
		std::string DetachControls();
		std::string DetachDemos();
		// What is detached stays that way.
		std::string ChooseLayout(ButtonLayout layout);
		std::string ResetPositions();
		// The player drags the buttons into another order now.
		std::string EditOrder();
		// For the right mouse button. Returns false if there's nothing for it under the pointer.
		bool RightClick();
		// For one of the buttons for demos, with the demo that's selected in the small menu.
		std::string RunDemo(MenuAction action);
		// Where the buttons were in the last frame, or an empty area if they aren't detached. If there's more than one part, it's the first.
		Area Buttons() const { return pieces.empty() ? Area() : pieces.front().area; }
		// Whether something of the menus or of the guide is there.
		bool Covers(const Area& area) const;
		// What a key does there while the menu is closed. The other keys are for GameAction().
		MenuAction DetachedAction(int key, bool demo);
		bool IsPointerKey(int key);
		// The one to hold for turning a camera, which can't be the one for the pointer.
		bool IsTurnKey(int key);
		// The guide for the first start.
		bool ShowsGuide() const;
		void StartGuide();
		void EndGuide();
		// At the bottom of the open menu.
		void Tell(const std::string& text) { message = text; }
		// What the player has to hold, or an empty text without a key.
		std::string HowToTurn();
		// Tells the player where to get ffmpeg, in the same place as the guide.
		void AskForFfmpeg() { ffmpeg = FfmpegQuestion::ASKS; }
		bool AsksForFfmpeg() const { return ffmpeg != FfmpegQuestion::NO; }
		void ForgetFfmpeg() { ffmpeg = FfmpegQuestion::NO; }
		// The button under the pointer in the last frame, for looking into problems.
		std::string PointedButton();
		// If the player chose one, the menu only gets the mouse and the keys while it's held. The game has them before that.
		bool HasPointerKey();
		// With the shared pointer, the whole menu has the mouse while it's open, and the key is only for pinned things.
		bool mouse_when_open = false;
		bool OpenNeedsPointerKey() { return !mouse_when_open && HasPointerKey(); }
		// The player holds it, or lets go of it.
		void Point(bool on);
		// The same in the middle of the screen, for something that isn't on a menu.
		void PointAtScreen(int width, int height);
		void DrawPointer(Canvas& canvas);
		// Whether this key does something in the open menu now.
		bool Uses(int key);
		bool IsOpen() const { return open; }
		// All keys are for a name now, or for choosing a key.
		bool Typing() const { return typing || searching || changed_key >= 0; }
		bool ChoosingKey() const { return changed_key >= 0; }
		// Also if the player holds something with the mouse.
		bool Busy() const { return Typing() || ordering || dragged >= 0 || moving || moving_buttons || scrolled || resized.held || !drop.choices.empty(); }

		void KeyDown(int key, bool shift);
		// A typed character as UTF-8, with the player's keyboard layout. While there are these, keys don't type.
		void TypeText(const std::string& text);
		bool system_typing = false;
		void KeyUp(int key);
		void MoveMouse(float x, float y);
		// The same, to this place.
		void PointAt(float x, float y);
		// While the menu is closed, this only draws the detached buttons.
		// It stays away from the camera's picture if there's room.
		void Draw(Canvas& canvas, const Area* picture);

	private:
		struct Button
		{
			MenuAction action;
			Area area;
			int own = -1; // In this menu of the player.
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
			enum What { BLOCK, TAB, CONTROLS, DEMOS, OWN } what = BLOCK;
			Area area = {};
			int columns = 1;
			int rows = 0; // Of the list with the demos.
			int own = -1; // For OWN.
		};

		// A line of the dropdown menu.
		struct Choice
		{
			std::string text;
			std::function<std::string()> run; // Returns what to tell the player.
			MenuAction action = MenuAction::NONE;
			bool enabled = true;
			bool chosen = false; // It's like that already.
		};

		// What the player types a name for.
		enum class Naming { CAMERA, KIND, DEMO, NEW_MENU, OWN_MENU, PRESET, NEW_SAVE, SAVE };

		// The rows for the player's menus, on the page for the menu.
		struct OwnRow
		{
			enum { NEW, CHOOSE, RENAME, SHOWN, COLUMNS, ADD, BUTTON, REMOVE, SAVE_PRESET, PRESET } what;
			int which = 0; // The button or the preset.
		};

		// In dropdown.cpp.
		void OpenDrop(const std::string& title, std::vector<Choice> choices);
		// For the buttons that do the same. They can be for what is pinned.
		std::vector<Choice> Choices(const std::vector<MenuAction>& some, bool pinned);
		void DropForCamera();
		void DropForList();
		void DropForDemo(bool pinned);
		void DropForSpeed();
		// Asks what a new save is for, if there's more than one answer.
		void DropForNewSave();
		void ClickDrop();
		void Choose(int choice);
		void DrawDrop(Canvas& canvas);
		bool RightClickPiece(const Piece& piece);
		bool RightClickRow();

		// In resize.cpp.
		// Starts if the pointer is on an edge.
		bool HoldCorner();
		// The edges under the pointer, or 0. The piece is nullptr for the menu itself.
		bool PointedCorner(const Piece*& piece) const;
		void Resize(Canvas& canvas);
		bool Resizes(const Piece& piece) const { return resized.held && !resized.menu && resized.what == piece.what && resized.own == piece.own; }
		// The edges that the player doesn't hold stay where they are.
		void PutResized(Area& area, float& x, float& y) const;
		void StopResizing();
		void DrawCorner(Canvas& canvas, const Piece* piece);

		// In own.cpp.
		void SaveOwn();
		void AddOwnRows(std::vector<Setting>& rows, std::vector<OwnRow>& what);
		std::string SetOwnRow(const OwnRow& row, float value);
		void DropForOwn(int menu, MenuAction button);
		void DropForAdding(int menu);
		void DropForPreset(const std::string& name);
		std::string RemoveOwnButton(int menu, MenuAction button);
		std::vector<MenuAction> ButtonsOfOwn(int menu) const;
		Piece OwnPiece(Canvas& canvas, int menu) const;
		std::string UniqueName(const std::string& name, int except) const;

		// In guide.cpp.
		struct GuideButton
		{
			std::string text;
			std::function<void()> run;
			bool main = false; // What most players want.
			Area area = {};
		};
		void UpdateGuide();
		void GoInGuide(int step);
		bool TriedInGuide(int step, const GuideFacts& now);
		void ChooseKeyInGuide(bool pointer);
		void ShowExample();
		void RemoveExample();
		void ChooseOwnButtons();
		std::string MenuKey();
		std::string HowToPress(MenuAction action);
		std::string HowToOpen();
		bool OpenInGuide();
		void ShowInGuide(MenuTab shown);
		void GuideText(std::string& heading, std::string& text, std::vector<GuideButton>& choices);
		void DrawGuide(Canvas& canvas, const Area* picture);
		void PlaceGuide(const Canvas& canvas, int width, int height, const Area* picture);
		bool ClickGuide();
		void MoveGuide();
		// What the player has to click now gets a frame.
		bool GuideMarks(MenuAction action) const;
		bool GuideMarksTab(MenuTab shown) const;
		bool GuideMarksSetting(const std::string& name) const;
		// It blinks.
		void DrawMark(Canvas& canvas, const Area& area);

		// Everything on a page, with the rows that the menu has itself.
		std::vector<Setting> PageSettings(MenuTab where, MenuPage from);
		std::string SetPlace(int place, float value);
		bool Shows(const Setting& row) const;
		void StartNaming(Naming what, const std::string& name);
		void AddTyped(const std::string& text);
		std::string ConfirmName();
		std::string SelectedPath() const;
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
		bool Active() const { return pointing || (open && (mouse_when_open || !PointerKey())); }
		bool KeysWork() const { return Active() || !actions.KeysNeedPointer(); }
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
		// With the shared look, the button menus are beside the open menu, pinned or not.
		bool Beside() const { return open && mouse_when_open; }
		bool HasTabPiece() const { return tab_detached || Beside(); }
		bool HasControlsPiece() const { return controls_detached || Beside(); }
		// The tab with the demos has them already.
		bool HasDemoPiece() const { return Beside() ? !ShowsDemos() : demos_detached; }
		// Pinned ones also stay while the menu is closed.
		bool Pinned(Piece::What what) const;
		// For pinning one that's beside the menu.
		void KeepPlace(Piece::What what, float& x, float& y) const;
		Piece Block(Canvas& canvas, int columns) const;
		void PlaceBeside(Canvas& canvas, std::vector<Piece>& waiting);
		void DropForPinned();
		Area pinned_button = {}, actions_button = {};
		void DrawHeader(Canvas& canvas, Area area, int side);
		void DrawNewCamera(Canvas& canvas, const Area& area);
		void DropForActions();
		// A list of all of a setting's values, if it has more than two. Returns false otherwise.
		bool ListsChoices(const Setting& shown) const;
		void DropForSetting(int index);
		// What the list at the side has: the cameras, or the tree of the tab for options.
		std::vector<std::string> Names() const;
		int SelectedName() const;
		void ClickName(int name);
		void MoveName(int direction);
		void ReadTree();
		void ShowOptions(MenuPage page, const std::string& part);
		// Opens its folder, and selects it. This is its place in the whole page.
		void ShowPlace(int place);
		// Opens or closes the settings for switching.
		void ToggleSwitching();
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
		bool ClickDemos();
		// For changing the order. Returns false if the pointer isn't on one of these.
		bool HoldButton(const std::vector<Button>& list);
		void HoldBar(List& list);
		// From a button on the screen, also while the menu is closed.
		void RunDetached(MenuAction action);
		// The one under the pointer, or nullptr.
		const Piece* PointedPiece() const;
		void Wheel(int direction);
		void DrawTabs(Canvas& canvas, const Area& area);
		void DrawBar(Canvas& canvas, List& list);
		void DrawNames(Canvas& canvas);
		// The place for the lock in the list with the cameras. The number is the row on the screen.
		Area LockArea(int row) const;
		// The camera with the lock under the pointer, or -1.
		int LockUnderPointer();
		// Returns where the columns start.
		std::vector<int> DrawDemo(Canvas& canvas, const Setting& demo, const Area& area, const Color& name, const Color& columns);
		// A click on one sorts the list.
		void DrawHeadings(Canvas& canvas, const Area& area);
		// Instead of the settings, while there's no camera.
		void DrawFirstSteps(Canvas& canvas, const Area& area);
		void DrawSettings(Canvas& canvas);
		std::vector<MenuAction> ShownButtons() const;
		// Not every camera or preset has this one.
		bool Offers(MenuAction action) const;
		bool OwnPreset() const { return setting >= 0 && setting < static_cast<int>(settings.size()) && settings[setting].own; }
		std::vector<MenuAction> TabButtons(MenuTab where, MenuPage from) const;
		std::vector<MenuAction> CommonButtons() const;
		// Of the ones on the screen. What can't do anything now only takes room there.
		std::vector<MenuAction> Useful(std::vector<MenuAction> some) const;
		// A tab that has this action, and the shown ones come first.
		MenuTab TabOf(MenuAction action) const;
		// For the buttons for demos, or nullptr.
		const Setting* SelectedDemo() const;
		void RefreshDemos(bool now);
		void DrawButton(Canvas& canvas, MenuAction action, const Area& place, std::vector<Button>& drawn);
		// Returns the height.
		int DrawGrid(Canvas& canvas, const std::vector<MenuAction>& some, const Area& area, int columns, std::vector<Button>& drawn, int own_menu = -1);
		// Remembers what is under the pointer, for its explanation. Returns whether it should look like that.
		bool Hover(MenuAction action, const Area& area);
		// The text can be empty, and then there's only the pin.
		void DrawPin(Canvas& canvas, MenuAction action, const std::string& text, const Area& area, bool pinned);
		void DrawSymbolButton(Canvas& canvas, MenuAction action, const Area& area, std::vector<Button>& drawn);
		// The buttons for demos with their symbols, in one row or in two. Returns the height.
		int DrawSymbols(Canvas& canvas, const Area& area, bool two_rows, std::vector<Button>& drawn);
		int SymbolsWidth() const; // Of the wider row.
		int MovingWidth() const { return 4 * (row_height * 3 / 2 + 4) + 2 * row_height; }
		int SpeedWidth() const { return 4 * row_height + 2 * 4; }
		int SymbolsHeight() const { return row_height + 8; }
		void DrawDemos(Canvas& canvas, const Piece& piece, Area inside);
		void DrawHelp(Canvas& canvas);
		// The background of something that's on top of the menus.
		void DrawPopup(Canvas& canvas, const Area& box);
		void MoveInOrder();
		// The ones in the menu.
		void DrawButtons(Canvas& canvas, const Area& area);
		// For moving the buttons out of the menu. Returns the width.
		int DrawDetach(Canvas& canvas, int right, int y);
		int ButtonsWidth(Canvas& canvas) const;
		// Its size, with this many columns or what fits.
		Piece Group(Canvas& canvas, bool controls, int columns) const;
		int TabsWidth(Canvas& canvas) const;
		void PlaceDetached(Canvas& canvas);
		// Finds the place of the controls, if they are next to the buttons of the tab.
		void PutBeside(const Canvas& canvas, Area area);
		void DrawDetached(Canvas& canvas);
		// Nothing there is under the pointer if the guide is.
		void UnderGuide(const std::function<void()>& draw);
		void DrawPiece(Canvas& canvas, const Piece& piece);
		// Away from the detached buttons and the camera's picture, as far as there's room.
		void FindRoom(const Canvas& canvas, const Area* picture);
		std::string ButtonText(MenuAction action);
		std::string ButtonKey(MenuAction action) const;
		// The time in the demo where the pointer is.
		double PointedTime() const;
		void DrawTimeline(Canvas& canvas, const Area& area);

		MenuActions& actions;
		bool open = false, typing = false;
		Naming naming = Naming::CAMERA;
		std::string named_demo; // Its path.
		int save_choice = 0; // What the new save is for.
		bool opened_for_adding = false, opened_for_naming = false;
		struct
		{
			std::string title;
			std::vector<Choice> choices;
			int asked = -1; // This one needs another click.
			float x = 0, y = 0;
			bool numbers = false; // The keys 1 to 9 choose one. It's in the middle of the menu if the pointer isn't there.
			std::string camera; // The selected one. If that's another one, the choices aren't right anymore.
		} drop;
		std::vector<Area> drop_places; // In the last frame.
		Area drop_area;
		struct
		{
			bool held = false;
			bool menu = false;
			Piece::What what = Piece::BLOCK;
			int own = -1;
			Area start;
			float from_x = 0, from_y = 0;
		} resized;
		int panel_others = 0, least_width = 0; // The height of everything but the lists, in the last frame.
		std::vector<OwnMenu> own;
		struct
		{
			int step = -2; // In the last frame.
			int cameras = 0; // When the step started.
			bool started = false; // Flying, which also has to stop.
			bool done = false;
			bool opened = false; // The guide opened the menu, so it also closes it.
			bool pointer_chosen = false, chooses_pointer = false;
			std::string example; // The name of the menu that the player maybe doesn't want.
			bool held = false;
			float x = -1, y = -1; // Where the player moved it.
		} guide;
		enum class FfmpegQuestion { NO, ASKS, DOWNLOADS } ffmpeg = FfmpegQuestion::NO;
		void FfmpegText(std::string& heading, std::string& text, std::vector<GuideButton>& choices);
		int cameras_for_guide = 0, guide_place = 7;
		Area guide_area;
		std::vector<GuideButton> guide_buttons;
		int chosen_own = 0; // The one in the options.
		std::vector<OwnRow> own_rows;
		int own_start = 0; // Where these start on their page.
		MenuTab tab = MenuTab::CAMERAS;
		MenuTab tab_before_options = MenuTab::CAMERAS;
		MenuTab button_tab = MenuTab::CAMERAS;
		MenuPage page = MenuPage::MAIN;
		MenuPage options_page = MenuPage::CAMERA_OPTIONS; // The last one.
		std::vector<std::string> cameras;
		std::vector<Setting> settings; // The shown ones, with the folders.
		std::vector<int> places; // Where these are in the whole page, or -1 for a folder.
		std::vector<std::string> parts; // Of everything on the page.
		bool has_more = false; // The page has settings that aren't always shown.
		bool shows_whole = false; // One of its settings was searched for, so this part has all of them.
		std::string whole_part;
		std::set<std::string> closed_parts = { "Starting and stopping", SWITCHING_PART };
		// The list at the side of the tab for options.
		struct Branch
		{
			std::string text;
			MenuPage page;
			std::string part;
			bool folder;
		};
		std::vector<Branch> tree, leaves; // What is shown, and everything that can be selected.
		std::string options_part; // The selected one, on the page for options.
		std::set<MenuPage> closed_pages = { MenuPage::NEW_CAMERA_OPTIONS, MenuPage::MENU_OPTIONS, MenuPage::KEYS }; // So that all pages fit at first.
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
			enum { IN_GAME, OPEN, ACTION, RESET } what;
			MenuTab tab;
			int action;
		};
		std::vector<KeyRow> key_rows;
		int changed_key = -1; // The place of the key that gets chosen now.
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
		ButtonLayout layout = ButtonLayout::BLOCK;
		bool tab_detached = false, controls_detached = false, demos_detached = false; // The buttons have their own place, also as a part of the room.
		bool controls_beside = false; // Next to the ones of the tab, wherever these are.
		float buttons_x = -1, buttons_y = -1, controls_x = -1, controls_y = -1, demos_x = -1, demos_y = -1; // Less than 0 if they never had one.
		Piece::What held_piece = Piece::BLOCK; // The one that moves.
		int held_own = -1;
		std::vector<Setting> demo_rows; // In the small menu.
		int demo_setting = 0; // The selected one of these.
		List demo_list;
		double demos_read = -100;
		std::string playing_demo; // Its name in the list, which gets selected when it starts.
		bool ordering = false; // The player drags the buttons into another order.
		MenuAction held_button = MenuAction::NONE; // The one that they hold then.
		MenuAction hovered = MenuAction::NONE, last_hovered = MenuAction::NONE;
		double hovered_since = 0;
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
		std::vector<Button> small_buttons; // For moving parts in and out of the menu.
		Area done; // Ends changing the order.
		std::vector<Row> rows;
		std::vector<Area> headings;
		Timeline timeline;
		Area timeline_area, timeline_track;
		Area panel, title, close, search_area, tabs[TAB_COUNT];
		Area button_tabs[TAB_COUNT];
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
	// Between words, so that no line is wider than that.
	std::vector<std::string> SplitText(Canvas& canvas, const std::string& text, int width);
	// From one corner to the other. Unlike areas, these can end in the middle of a pixel.
	void FillBox(const Line& corners, const Color& color);
	void DrawLines(const std::vector<Line>& lines, float width, const Color& color);
}
