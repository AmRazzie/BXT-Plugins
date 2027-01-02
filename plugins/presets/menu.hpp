#pragma once

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace presets
{
	struct Color
	{
		float r, g, b, a = 1;
	};

	// In the units of the menus: pixels when the menus have a size of 100%.
	struct Area
	{
		float x = 0, y = 0, width = 0, height = 0;

		bool Has(float px, float py) const;
	};

	// The same order as bxt_font and bxt_align.
	enum class Font { SMALL, SMALL_BOLD, NORMAL, BOLD, TITLE, LARGE };
	enum class Align { LEFT, MIDDLE, RIGHT };
	enum class Icon { CLOSE, CHECK };

	// What the player has chosen for all menus.
	struct Look
	{
		float width = 1280, height = 720; // Of the screen.
		float top = 0; // The bar for switching menus is this high, and the menu stays below it.
		float row_height = 26, text_size = 13;
		Color accent, background, title, control, text, gray_text, border, divider, error;
	};

	struct Canvas
	{
		virtual ~Canvas() = default;
		virtual void Fill(const Area& area, const Color& color, float radius = 0) = 0;
		virtual void Border(const Area& area, const Color& color, float radius = 0) = 0;
		virtual void Text(const Area& area, const std::string& text, const Color& color, Font font = Font::NORMAL, Align align = Align::LEFT) = 0;
		virtual float TextWidth(const std::string& text, Font font = Font::NORMAL) = 0;
		virtual void Symbol(const Area& area, Icon icon, const Color& color) = 0;
		virtual void Clip(const Area& area) = 0;
		virtual void Unclip() = 0;

		Look look;
	};

	// What the menu does. The functions return what to tell the player.
	struct Actions
	{
		struct Result
		{
			bool ok;
			std::string text;
		};

		// Something that loading would change, such as { "sensitivity", "3 -> 2.5" }.
		struct Change
		{
			std::string name, value;
		};

		struct Summary
		{
			std::string contents, difference;
			std::vector<Change> changes;
		};

		virtual ~Actions() = default;
		virtual std::vector<std::string> Names() = 0;
		virtual Summary Describe(const std::string& name) = 0;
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

	// Where the menu is. The place is a part of the free room: 0 is at the left or the top, and 1 at the right or the bottom.
	struct Place
	{
		float x = 0.03f, y = 0.15f;
		float width = 650, height = 514; // It's never bigger than the screen.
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
		bool Typing() const { return open && (mode == Mode::NEW || mode == Mode::RENAME); }

		// Returns false if the menu doesn't use the key, so that the game can have it.
		bool KeyDown(int key, bool shift);
		// The left mouse button is up again.
		void Release() { drag = nullptr; }
		void PointAt(float x, float y);
		// The keys that walk. The menu leaves them to the game.
		void SetWalkingKeys(std::set<int> keys) { walking = std::move(keys); }
		// Reads the presets again.
		void Refresh();
		// Shows this and reads the presets again.
		void Tell(const Actions::Result& result);
		void Draw(Canvas& canvas);

		Place place;

	private:
		enum class Mode { LIST, NEW, RENAME, UPDATE, REMOVE };
		enum class Action { LOAD, NEW, UPDATE, RENAME, REMOVE, UNDO, RESTORE, CLOSE, OK, CANCEL };

		struct Target
		{
			Area area;
			std::function<void()> click;
		};

		struct Scroll
		{
			int first = 0, count = 0, visible = 1;
			Area area;

			void By(int rows);
		};

		const std::string* Selected() const;
		bool Enabled(Action action);
		void Run(Action action);
		void Confirm();
		bool Saving() const { return mode == Mode::NEW || mode == Mode::UPDATE; }
		void Select(const std::string& name);
		void Move(int rows);
		void Click();

		bool Over(const Area& area) const;
		void Click(const Area& area, std::function<void()> click);
		void Help(const Area& area, const std::string& text);
		// A key that walks isn't written on the button, and doesn't press it.
		void Button(Canvas& canvas, const Area& area, Action action, const std::string& text, const std::string& key, int code,
			const std::string& about, bool important = false);
		void Heading(Canvas& canvas, const Area& row, const std::string& text);
		void Checkbox(Canvas& canvas, const Area& row, bool on);
		void Switch(Canvas& canvas, const Area& area, bool on);
		float Paragraph(Canvas& canvas, const Area& area, const std::string& text, const Color& color, int most_lines);
		void DrawScrollbar(Canvas& canvas, Scroll& list, float row_height);
		void DrawNames(Canvas& canvas, const Area& area);
		void DrawPreset(Canvas& canvas, const Area& area);
		void DrawQuestion(Canvas& canvas, const Area& window);

		Actions& actions;
		bool open = false;
		Mode mode = Mode::LIST;
		std::vector<std::string> names;
		int selected = 0;
		bool show_selected = false; // The list scrolls to it when it's drawn next.
		std::string typed;
		unsigned parts = 0;
		Actions::Summary summary;
		Actions::Result message{ true, "" };
		std::set<int> walking;

		Scroll list, changes;
		std::vector<Target> targets;
		std::function<void(float, float)> drag;
		std::string help;
		float pointer_x = -1, pointer_y = -1;
	};
}
