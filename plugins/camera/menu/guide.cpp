// The guide for the first start. It asks if the player wants it, and every step tells what to do and if that worked.

#include "actions.hpp"
#include "layout.hpp"
#include "style.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <utility>

#include <hlsdk.hpp>
#include "HLSDK/public/keydefs.h"

namespace camera
{
	namespace
	{
		// The numbers that the player sees are the ones of these steps.
		enum Step { ENDED = -1, ASKS, KEYS, FIRST_CAMERA, FOLLOWS, FREECAM, VIDEO, DEMOS, OWN_MENU, READY };
		constexpr int LAST_NUMBER = OWN_MENU;
		constexpr const char* EXAMPLE = "My menu";
		constexpr const char* FOLLOW_ROW = "Follow";
		const std::vector<MenuAction> EXAMPLE_BUTTONS = { MenuAction::PLACE, MenuAction::FREECAM, MenuAction::SWITCH, MenuAction::RECORD };

		std::vector<std::string> ExampleNames()
		{
			std::vector<std::string> names;
			for (const auto action : EXAMPLE_BUTTONS)
				names.push_back(ActionName(action));
			return names;
		}

		std::string Quoted(const std::string& text)
		{
			return "\"" + text + "\"";
		}
	}

	std::vector<std::string> SplitText(Canvas& canvas, const std::string& text, int width)
	{
		std::vector<std::string> lines(1);
		std::istringstream stream(text);
		for (std::string word; stream >> word;) {
			auto& line = lines.back();
			if (!line.empty() && canvas.TextWidth(line + " " + word) > width)
				lines.push_back(word);
			else
				line += (line.empty() ? "" : " ") + word;
		}
		return lines;
	}

	bool Menu::Covers(const Area& area) const
	{
		return (open && Shared(area, panel) > 0) || (ShowsGuide() && Shared(area, guide_area) > 0)
			|| std::any_of(pieces.begin(), pieces.end(), [&](const Piece& piece) { return Shared(area, piece.area) > 0; });
	}

	bool Menu::ShowsGuide() const
	{
		if (ffmpeg != FfmpegQuestion::NO)
			return true;
		const int step = actions.GuideStep();
		// The question can wait until the demo is over.
		return step != ENDED && !(step == ASKS && actions.ForGuide().demo);
	}

	void Menu::StartGuide()
	{
		guide = {};
		actions.SetGuideStep(KEYS);
	}

	void Menu::EndGuide()
	{
		const bool finished = actions.GuideStep() == READY;
		if (!finished)
			RemoveExample();
		guide = {};
		actions.SetGuideStep(ENDED);
		if (finished)
			return;
		const std::string text = "You can start the guide again with the button \"Start guide\" in the options.";
		if (open)
			message = text;
		else
			actions.Tell(text);
	}

	void Menu::GoInGuide(int step)
	{
		// The player didn't say yet that they want to keep it.
		if (actions.GuideStep() == OWN_MENU && step < OWN_MENU)
			RemoveExample();
		// Only the place stays.
		const float x = guide.x, y = guide.y;
		const bool opened = guide.opened;
		guide = {};
		guide.opened = opened;
		guide.x = x;
		guide.y = y;
		actions.SetGuideStep(step);
	}

	void Menu::RemoveExample()
	{
		if (guide.example.empty())
			return;
		own = ReadOwnMenus(actions.OwnMenus());
		own.erase(std::remove_if(own.begin(), own.end(), [&](const OwnMenu& menu) { return menu.name == guide.example; }), own.end());
		SaveOwn();
		guide.example.clear();
	}

	std::string Menu::MenuKey()
	{
		for (const auto opened : { MenuTab::CAMERAS, LAST_TAB, MenuTab::PATH, MenuTab::DEMOS, MenuTab::SAVES, MenuTab::OPTIONS }) {
			const auto name = OpenKeyName(opened);
			if (!name.empty())
				return name;
		}
		return "";
	}

	void Menu::ChooseKeyInGuide(bool pointer)
	{
		if (!open)
			actions.RunInGame(MenuAction::OPTIONS);
		if (!open)
			return;
		ShowTab(MenuTab::OPTIONS);
		ShowOptions(MenuPage::KEYS, pointer ? "Every tab" : "General");
		Refresh();
		const auto row = std::find_if(key_rows.begin(), key_rows.end(), [&](const KeyRow& row) {
			return pointer ? row.what == KeyRow::ACTION && ACTIONS[static_cast<int>(row.tab)][row.action].action == MenuAction::POINTER
				: row.what == KeyRow::OPEN && row.tab == MenuTab::CAMERAS;
		});
		if (row == key_rows.end())
			return;
		ShowPlace(static_cast<int>(row - key_rows.begin()));
		Step(setting, 1);
		guide.chooses_pointer = pointer;
	}

	bool Menu::OpenInGuide()
	{
		if (open)
			return true;
		actions.RunInGame(MenuAction::OPTIONS);
		guide.opened = open;
		return open;
	}

	// A step about a page of the menu shows that page.
	void Menu::ShowInGuide(MenuTab shown)
	{
		if (!OpenInGuide())
			return;
		ShowTab(shown);
		if (shown == MenuTab::OPTIONS) {
			closed_pages.erase(MenuPage::CAMERA_OPTIONS);
			closed_parts.erase("Quality");
			ShowOptions(MenuPage::CAMERA_OPTIONS, "Recording");
		} else if (page != MenuPage::MAIN) {
			ShowPage(MenuPage::MAIN);
		}
		Refresh();
	}

	// Whether the player did what this step is about.
	bool Menu::TriedInGuide(int step, const GuideFacts& now)
	{
		const auto stopped = [&](bool runs) {
			guide.started = guide.started || runs;
			return guide.started && !runs;
		};
		switch (step) {
		case KEYS: return guide.pointer_chosen && open && !Typing() && !MenuKey().empty();
		case FIRST_CAMERA: return now.cameras > guide.cameras;
		case FOLLOWS: return now.follows;
		case FREECAM: return stopped(now.flies);
		// Nobody needs a video only for the guide.
		case VIDEO: return true;
		case DEMOS: return open && tab == MenuTab::DEMOS;
		default: return false;
		}
	}

	void Menu::UpdateGuide()
	{
		const int step = std::min(std::max(actions.GuideStep(), static_cast<int>(ENDED)), static_cast<int>(READY));
		if (step == ENDED)
			return;
		const auto now = actions.ForGuide();
		guide.opened = guide.opened && open;
		if (guide.step != step) {
			guide.step = step;
			guide.cameras = now.cameras;
			if (step == FOLLOWS)
				ShowInGuide(MenuTab::CAMERAS);
			else if (step == VIDEO)
				ShowInGuide(MenuTab::OPTIONS);
			else if (step == DEMOS)
				ShowInGuide(MenuTab::DEMOS);
			else if (guide.opened)
				Close();
			guide.done = TriedInGuide(step, now);
			if (step == OWN_MENU)
				ShowExample();
			// Its buttons are the ones to click, also in what is pinned.
			if (step == FIRST_CAMERA && !guide.done)
				ShowTab(MenuTab::CAMERAS);
			return;
		}
		// Loading another map takes some away.
		guide.cameras = std::min(guide.cameras, now.cameras);
		if (guide.chooses_pointer && changed_key < 0) {
			guide.chooses_pointer = false;
			guide.pointer_chosen = PointerKey() != 0;
		}
		// The player decides when it goes on, but then the button for that blinks.
		guide.done = guide.done || TriedInGuide(step, now);
	}

	// A small menu that is already there, so that the player sees what it's about.
	void Menu::ShowExample()
	{
		own = ReadOwnMenus(actions.OwnMenus());
		// It can still be there from before the game was closed.
		const auto old = std::find_if(own.begin(), own.end(), [](const OwnMenu& menu) { return menu.name == EXAMPLE && menu.buttons == ExampleNames(); });
		if (old == own.end() && !own.empty())
			return;
		if (old == own.end()) {
			OwnMenu menu;
			menu.name = EXAMPLE;
			menu.x = 0.02f;
			menu.y = 0.5f;
			menu.buttons = ExampleNames();
			own.push_back(menu);
			SaveOwn();
		}
		guide.example = EXAMPLE;
	}

	bool Menu::GuideMarks(MenuAction action) const
	{
		if (guide.done || guide.step != actions.GuideStep())
			return false;
		const bool no_camera = cameras_for_guide == 0;
		switch (guide.step) {
		case FIRST_CAMERA: return action == MenuAction::ADD;
		case FOLLOWS: return no_camera && action == MenuAction::ADD;
		case FREECAM: return action == MenuAction::FREECAM;
		default: return false;
		}
	}

	bool Menu::GuideMarksTab(MenuTab shown) const
	{
		if (guide.done || guide.step != actions.GuideStep() || shown == tab)
			return false;
		if (shown == MenuTab::CAMERAS)
			return guide.step == FIRST_CAMERA || guide.step == FOLLOWS;
		return guide.step == DEMOS && shown == MenuTab::DEMOS;
	}

	bool Menu::GuideMarksSetting(const std::string& name) const
	{
		return !guide.done && guide.step == FOLLOWS && guide.step == actions.GuideStep() && tab == MenuTab::CAMERAS && page == MenuPage::MAIN && name == FOLLOW_ROW;
	}

	void Menu::DrawMark(Canvas& canvas, const Area& area)
	{
		// The frame is outside, so that the text stays readable. It never disappears completely.
		constexpr int WIDTH = 3;
		constexpr double SECONDS = 1;
		const auto light = static_cast<float>(0.5 + 0.5 * std::cos(actions.Time() / SECONDS * 2 * 3.14159265));
		auto frame = ACCENT, inside = ACCENT;
		frame.a = 0.35f + 0.65f * light;
		inside.a = 0.35f * light;
		canvas.Fill(area, inside);
		canvas.Fill({ area.x - WIDTH, area.y - WIDTH, area.width + 2 * WIDTH, WIDTH }, frame);
		canvas.Fill({ area.x - WIDTH, area.y + area.height, area.width + 2 * WIDTH, WIDTH }, frame);
		canvas.Fill({ area.x - WIDTH, area.y, WIDTH, area.height }, frame);
		canvas.Fill({ area.x + area.width, area.y, WIDTH, area.height }, frame);
	}

	// How to use a button from where the player is now.
	std::string Menu::HowToPress(MenuAction action)
	{
		const auto pointer = KeyName(PointerKey()), key = ButtonKey(action), name = Quoted(ButtonText(action));
		const auto shown = [&](const std::vector<Button>& some) {
			return std::any_of(some.begin(), some.end(), [&](const Button& button) { return button.action == action; });
		};
		std::string text = shown(detached_buttons) || (open && shown(buttons)) ? ""
			: open ? "Click the tab \"Cameras\". Then " : HowToOpen() + ". Then ";
		text += pointer.empty() ? (text.empty() ? "Click " : "click ") + name : (text.empty() ? "Hold " : "hold ") + pointer + " and click " + name;
		if (!key.empty())
			text += pointer.empty() ? ", or press " + key : ", or press " + key + " while you hold it";
		return text + ".";
	}

	std::string Menu::HowToOpen()
	{
		const auto key = MenuKey();
		return key.empty() ? "Open the menu with the command bxt_camera_menu" : "Open the menu with " + key;
	}

	void Menu::GuideText(std::string& heading, std::string& text, std::vector<GuideButton>& choices)
	{
		const auto pointer = KeyName(PointerKey());
		const bool no_camera = cameras_for_guide == 0;
		const auto needs_camera = [&] { return "This needs a camera first. " + HowToPress(MenuAction::ADD); };
		switch (guide.step) {
		case ASKS:
			heading = "Welcome to the camera plugin";
			text = "Do you want a short guide? It shows you the most important things while you try them, and you can start it later in the options too. "
				+ (pointer.empty() ? "Open the menu to click here, or use the command bxt_camera_guide." : "Hold " + pointer + " to use the mouse here.");
			choices = {
				{ "Start the guide", [this] { GoInGuide(KEYS); }, true },
				{ "No thanks", [this] { EndGuide(); } },
			};
			break;
		case KEYS:
			heading = "Your keybinds";
			if (!guide.pointer_chosen) {
				const auto choose = GuideButton{ "Choose another", [this] { ChooseKeyInGuide(true); } };
				if (Typing())
					text = "Press the key that should give you the mouse.";
				else if (pointer.empty())
					text = "The open menu has your mouse and all keys now. With a keybind to hold, you can still play while menus are on your screen.";
				else
					text = "While you hold " + pointer + ", the mouse is for the menus. When you let go, it's for the game again. A right click keeps the mouse until you press "
						+ pointer + " again. Which keybind do you want for this?";
				if (pointer.empty())
					choices = { { "Use ALT", [this] {
						SetKey("pointer", 0, K_ALT);
						guide.pointer_chosen = true;
					}, true }, choose, { "Keep it like this", [this] { guide.pointer_chosen = true; } } };
				else
					choices = { { "Keep " + pointer, [this] { guide.pointer_chosen = true; }, true }, choose };
				break;
			}
			if (guide.done) {
				text = "This is the whole menu, and " + MenuKey() + " closes it. Drag its top to move it, and drag its bottom right corner to change its size. "
					"The menus on your screen can do that too.";
			} else if (Typing()) {
				text = "Press the key that should open the menu.";
			} else if (MenuKey().empty()) {
				text = "The menus on your screen only have the most important buttons. Which keybind should open the whole menu?";
				choices = { { "Use F8", [this] { actions.SetOpenKey(MenuTab::CAMERAS, "F8"); }, true }, { "Choose another", [this] { ChooseKeyInGuide(false); } } };
			} else {
				text = "The menus on your screen only have the most important buttons. " + MenuKey() + " opens the whole menu. Try it now.";
				choices = { { "Choose another", [this] { ChooseKeyInGuide(false); } } };
			}
			break;
		case FIRST_CAMERA:
			heading = "Your first camera";
			text = guide.done ? "Here is your new camera. You see its picture in the corner of the screen, also while you play."
					+ (HowToTurn().empty() ? "" : " To turn it, " + HowToTurn() + ". One that watches you turns by itself.")
				: open && page == MenuPage::KINDS ? "Choose one of these presets. The camera gets placed where you are, and you can change everything about it later."
				: HowToPress(MenuAction::ADD) + " Then choose a preset, and the camera gets placed where you are.";
			break;
		case FOLLOWS:
			heading = "Let it follow you";
			text = guide.done ? "This camera follows you. \"Follow style\" lets it stay and watch you, or move behind you. "
					"The button \"" + ButtonText(MenuAction::SIMPLE) + "\" below the cameras switches between the most important settings and all of them."
				: no_camera ? needs_camera()
				: open ? "Click " + Quoted(FOLLOW_ROW) + " in the settings of the camera until it shows \"You\"."
				: HowToOpen() + ". In the settings of the camera, click " + Quoted(FOLLOW_ROW) + " until it shows \"You\".";
			break;
		case FREECAM:
			heading = "Fly around";
			text = guide.done ? "Your own view is back. If you find a good place while you fly, " + Quoted(ActionText(MenuAction::PLACE)) + " leaves a camera there."
				: guide.started ? "Fly with your keys for moving, and look around with the mouse. Jump goes up, and duck goes down. To stop: " + HowToPress(MenuAction::FREECAM)
				: HowToPress(MenuAction::FREECAM) + " You fly a camera then, and your player stays where they are.";
			break;
		case VIDEO:
			heading = "Record videos";
			text = Quoted(ActionText(MenuAction::RECORD)) + " records what the camera sees, and the same button stops it. The videos are in the folder bxt_plugins\\camera\\videos. "
				"In the options, \"Recording\" has what they show, their sounds and their quality.";
			break;
		case DEMOS:
			heading = "Watch your demos";
			text = guide.done ? "This is the tab \"Demos\". A click plays a demo, and then you can pause, go back, and use cameras too. It ends your current game, so save first."
				: open ? "Click the tab \"Demos\"." : HowToOpen() + ", and click the tab \"Demos\".";
			break;
		case OWN_MENU:
			heading = "A menu of your own";
			if (guide.example.empty()) {
				text = "You already have a menu of your own. A right click on it lets you add and remove buttons.";
				break;
			}
			text = "Do you want a menu with only the buttons that you use most? " + Quoted(guide.example) + " on your screen is an example. You can drag it to another place.";
			choices = {
				{ "Keep this one", [this] {
					guide.example.clear();
					GoInGuide(READY);
				}, true },
				{ "Choose the buttons", [this] { ChooseOwnButtons(); } },
				{ "No thanks", [this] {
					RemoveExample();
					GoInGuide(READY);
				} },
			};
			break;
		default:
			heading = "You're ready";
			text = "Right click a camera for everything it can do, and hold the mouse over a button to see what it's for. The command bxt_camera_help has the most important commands.";
			choices = { { "Close", [this] { EndGuide(); }, true } };
			break;
		}
	}

	void Menu::FfmpegText(std::string& heading, std::string& text, std::vector<GuideButton>& choices)
	{
		using Answer = MenuActions::Ffmpeg;
		const auto close = [this] { ffmpeg = FfmpegQuestion::NO; };
		const auto pointer = KeyName(PointerKey());
		const auto mouse = Active() ? "" : pointer.empty() ? " The command bxt_camera_ffmpeg opens the page too." : " Hold " + pointer + " to use the mouse here.";
		if (ffmpeg == FfmpegQuestion::ASKS) {
			heading = "ffmpeg isn't there";
			text = "Windows makes this video now, which can fail for big ones. The free program ffmpeg doesn't have that problem." + mouse;
			choices = {
				{ "Get ffmpeg", [this] {
					ffmpeg = FfmpegQuestion::DOWNLOADS;
					actions.Tell(actions.AnswerFfmpeg(Answer::PAGE));
				}, true },
				{ "Not now", close },
				{ "Don't ask again", [this, close] {
					close();
					actions.Tell(actions.AnswerFfmpeg(Answer::NEVER));
				} },
			};
			return;
		}
		heading = "Get ffmpeg";
		text = "Download ffmpeg-release-essentials.zip from the page in your browser. Copy only ffmpeg.exe from its folder bin to bxt_plugins\\camera. The next video uses it." + mouse;
		choices = {
			{ "Open that folder", [this] {
				const auto problem = actions.AnswerFfmpeg(Answer::FOLDER);
				if (!problem.empty())
					actions.Tell(problem);
			}, true },
			{ "Close", close },
		};
	}

	// The list with all buttons opens at the example, and it stays there for more than one.
	void Menu::ChooseOwnButtons()
	{
		const auto found = std::find_if(own.begin(), own.end(), [&](const OwnMenu& menu) { return menu.name == guide.example; });
		if (found == own.end())
			return;
		const int menu = static_cast<int>(found - own.begin());
		guide.example.clear();
		GoInGuide(READY);
		chosen_own = menu;
		if (!open)
			actions.RunInGame(MenuAction::OPTIONS);
		if (open) {
			ShowTab(MenuTab::OPTIONS);
			ShowOptions(MenuPage::MENU_OPTIONS, "Your menus");
			Refresh();
		}
		DropForAdding(menu);
	}

	void Menu::DrawGuide(Canvas& canvas, const Area* picture)
	{
		guide_area = {};
		guide_buttons.clear();
		if (!ShowsGuide())
			return;
		const bool asks = ffmpeg != FfmpegQuestion::NO;
		if (!asks) {
			cameras_for_guide = actions.ForGuide().cameras;
			UpdateGuide();
			// It just went on to the next step.
			if (guide.step != actions.GuideStep())
				UpdateGuide();
			if (!ShowsGuide() || guide.step != actions.GuideStep())
				return;
		}

		std::string heading, text;
		std::vector<GuideButton> choices, moves;
		asks ? FfmpegText(heading, text, choices) : GuideText(heading, text, choices);
		const bool counts = !asks && guide.step > ASKS && guide.step < READY;
		if (counts) {
			if (guide.step > KEYS)
				moves.push_back({ "Back", [this] { GoInGuide(guide.step - 1); } });
			// The last one has an answer to choose instead.
			if (guide.example.empty())
				moves.push_back({ "Next", [this] { GoInGuide(guide.step + 1); }, guide.done });
		}

		constexpr int LEAST_LINES = 3;
		const int width = std::min(canvas.TextWidth("While you hold ALT, the mouse is for the menus. When you let"), canvas.width - 4 * GAP) + 2 * GAP;
		const auto lines = SplitText(canvas, text, width - 2 * GAP);
		const int text_height = std::max(static_cast<int>(lines.size()), LEAST_LINES) * (canvas.line + 2);
		const int rows = !choices.empty() + counts;
		PlaceGuide(canvas, width, 2 * GAP + canvas.line + GAP / 2 + text_height + rows * (row_height + 4), picture);
		const auto& area = guide_area;

		// The background isn't transparent, because it's the most important thing now.
		if (canvas.styled)
			DrawPopup(canvas, area);
		else
			canvas.Fill(area, BACKGROUND);
		canvas.Fill({ area.x + (canvas.styled ? PANEL_RADIUS : 0), area.y, area.width - (canvas.styled ? 2 * PANEL_RADIUS : 0), 2 }, ACCENT);
		int y = area.y + GAP;
		canvas.Text(area.x + GAP, y, heading, ACCENT);
		if (counts) {
			const auto number = std::to_string(guide.step) + " / " + std::to_string(LAST_NUMBER);
			canvas.Text(area.x + width - GAP - canvas.TextWidth(number), y, number, GRAY);
		}
		y += canvas.line + GAP / 2;
		for (size_t i = 0; i < lines.size(); ++i)
			canvas.Text(area.x + GAP, y + static_cast<int>(i) * (canvas.line + 2), lines[i], WHITE);
		y += text_height + 4;

		const bool usable = Active() && drop.choices.empty();
		const auto draw = [&](GuideButton& button, int x) {
			button.area = { x, y, canvas.TextWidth(button.text) + 2 * GAP, row_height };
			const bool hover = usable && button.area.Has(mouse_x, mouse_y) && !guide.held;
			canvas.Box(button.area, hover ? HOVER : button.main ? SELECTED : BUTTON, RADIUS);
			canvas.Text(x + GAP, y + (row_height - canvas.line) / 2, button.text, button.main ? ACCENT : WHITE);
			guide_buttons.push_back(button);
			return x + button.area.width + 4;
		};
		int x = area.x + GAP;
		for (auto& button : choices)
			x = draw(button, x);
		if (!counts)
			return;
		if (!choices.empty())
			y += row_height + 4;
		x = area.x + GAP;
		for (auto& button : moves) {
			x = draw(button, x);
			if (button.main)
				DrawMark(canvas, guide_buttons.back().area);
		}
		GuideButton skip{ "Skip guide", [this] { EndGuide(); } };
		draw(skip, area.x + width - 3 * GAP - canvas.TextWidth(skip.text));
	}

	// Where it covers the least, and it stays there as long as that's right.
	void Menu::PlaceGuide(const Canvas& canvas, int width, int height, const Area* picture)
	{
		const Area screen{ 0, 0, canvas.width, canvas.height };
		if (guide.x >= 0) {
			guide_area = { PlaceAt(guide.x, canvas.width - width), PlaceAt(guide.y, canvas.height - height), width, height };
			return;
		}
		const auto covered = [&](const Area& place) {
			int pixels = picture ? Shared(place, *picture) : 0;
			if (open)
				pixels += Shared(place, panel);
			for (const auto& piece : pieces)
				pixels += Shared(place, piece.area);
			return pixels;
		};
		// The middle at the bottom is the best one, and then the one at the top.
		int least = -1;
		for (const int place : { guide_place, 7, 1, 6, 8, 0, 2, 3, 5 }) {
			const auto area = AtPlace(place, width, height, screen, GAP);
			const int pixels = covered(area);
			if (least >= 0 && pixels >= least)
				continue;
			least = pixels;
			guide_place = place;
			guide_area = area;
		}
	}

	bool Menu::ClickGuide()
	{
		if (!guide_area.Has(mouse_x, mouse_y))
			return false;
		for (const auto& button : guide_buttons)
			if (button.area.Has(mouse_x, mouse_y)) {
				// It can change the list.
				const auto run = button.run;
				run();
				return true;
			}
		guide.held = true;
		hold_x = mouse_x - guide_area.x;
		hold_y = mouse_y - guide_area.y;
		return true;
	}

	void Menu::MoveGuide()
	{
		guide.x = Part(mouse_x - hold_x, screen_width - guide_area.width);
		guide.y = Part(mouse_y - hold_y, screen_height - guide_area.height);
	}
}
