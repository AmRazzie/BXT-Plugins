// The dropdown menu for the right mouse button.

#include "actions.hpp"
#include "style.hpp"
#include "usage.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <utility>

namespace camera
{
	namespace
	{
		std::string SpeedText(float speed)
		{
			std::ostringstream text;
			text << speed;
			return text.str();
		}

		bool IsSpeed(MenuAction action)
		{
			return action == MenuAction::DEMO_SLOWER || action == MenuAction::DEMO_SPEED || action == MenuAction::DEMO_FASTER;
		}
	}

	void Menu::OpenDrop(const std::string& title, std::vector<Choice> choices)
	{
		drop = {};
		drop.title = title;
		drop.choices = std::move(choices);
		drop.x = mouse_x;
		drop.y = mouse_y;
		const auto names = actions.Cameras();
		const int selected = actions.Selected();
		drop.camera = selected < static_cast<int>(names.size()) ? names[selected] : "";
		// Until it's drawn, a click can't be on one of them.
		drop_places.clear();
	}

	std::vector<Menu::Choice> Menu::Choices(const std::vector<MenuAction>& some, bool pinned)
	{
		std::vector<Choice> choices;
		for (const auto action : some) {
			if (!Offers(action))
				continue;
			Choice choice;
			choice.text = ButtonText(action);
			choice.action = action;
			choice.enabled = Enabled(action);
			choice.run = [this, action, pinned] {
				if (pinned)
					RunDetached(action);
				else
					Run(action);
				return std::string();
			};
			choices.push_back(std::move(choice));
		}
		return choices;
	}

	void Menu::DropForCamera()
	{
		const bool path = tab == MenuTab::PATH;
		OpenDrop(cameras[camera], Choices(path ? std::vector<MenuAction>{ MenuAction::CONTROL, MenuAction::PATH_ADD, MenuAction::PATH_PLAY, MenuAction::PATH_CLEAR,
				MenuAction::RENAME, MenuAction::LOCK, MenuAction::REMOVE }
			: std::vector<MenuAction>{ MenuAction::CONTROL, MenuAction::TURN, MenuAction::SWITCH, MenuAction::RECORD, MenuAction::RENAME, MenuAction::LOCK,
				MenuAction::DEFAULTS, MenuAction::MAKE_DEFAULT, MenuAction::REMOVE }, false));
	}

	void Menu::DropForList()
	{
		OpenDrop("All cameras", Choices({ MenuAction::ADD, MenuAction::PLACE, MenuAction::PREVIOUS, MenuAction::NEXT, MenuAction::SAVE_NEW, MenuAction::LOAD_SAVE }, false));
	}

	void Menu::DropForDemo(bool pinned)
	{
		const auto demo = SelectedDemo();
		if (!demo)
			return;
		std::vector<MenuAction> some = { MenuAction::PLAY, MenuAction::PLAY_FOLDER };
		if (demo->folder == Setting::Folder::NO)
			some.insert(some.end(), { MenuAction::RENAME_DEMO, MenuAction::DELETE_DEMO });
		const auto start = demo->name.find_first_not_of(' ');
		OpenDrop(start == std::string::npos ? "" : demo->name.substr(start), Choices(some, pinned));
	}

	bool Menu::ListsChoices(const Setting& shown) const
	{
		return Beside() && page != MenuPage::KEYS && page != MenuPage::KINDS && !shown.slider && !shown.info && shown.choices.size() > 2;
	}

	void Menu::DropForSetting(int index)
	{
		const auto& shown = settings[index];
		std::vector<Choice> choices;
		for (size_t i = 0; i < shown.choices.size(); ++i) {
			Choice choice;
			choice.text = shown.choices[i];
			choice.chosen = static_cast<int>(i) == static_cast<int>(shown.value);
			choice.run = [this, place = places[index], i] {
				const auto text = SetPlace(place, static_cast<float>(i));
				Refresh();
				return text;
			};
			choices.push_back(std::move(choice));
		}
		OpenDrop(shown.name, std::move(choices));
	}

	// For the button above the settings.
	void Menu::DropForActions()
	{
		if (tab == MenuTab::DEMOS) {
			DropForDemo(false);
		} else if (tab == MenuTab::SAVES) {
			std::vector<MenuAction> some = { MenuAction::SAVE_NEW, MenuAction::SAVES_FOLDER };
			const auto names = Names();
			const int row = SelectedName();
			if (row >= 0 && row < static_cast<int>(names.size()) && names[row].find_first_of("+-") != names[row].find_first_not_of(' '))
				some = { MenuAction::SAVE_NEW, MenuAction::LOAD_SAVE, MenuAction::SAVE_OVER, MenuAction::RENAME_SAVE, MenuAction::DELETE_SAVE, MenuAction::SAVES_FOLDER };
			OpenDrop(actions.NameOfSave().empty() ? "Saves" : actions.NameOfSave(), Choices(some, false));
		} else if (camera < static_cast<int>(cameras.size())) {
			DropForCamera();
		}
		drop.x = static_cast<float>(actions_button.x);
		drop.y = static_cast<float>(actions_button.y + actions_button.height);
	}

	void Menu::DropForNewSave()
	{
		const auto names = actions.SaveChoices();
		std::vector<Choice> choices;
		for (size_t i = 0; i < names.size(); ++i) {
			Choice choice;
			choice.text = names[i];
			choice.run = [this, i] {
				save_choice = static_cast<int>(i);
				StartNaming(Naming::NEW_SAVE, actions.DefaultSaveName(static_cast<int>(i)));
				return std::string();
			};
			choices.push_back(std::move(choice));
		}
		if (choices.size() == 1) {
			choices.front().run();
			return;
		}
		OpenDrop("What is it for?", std::move(choices));
		drop.numbers = true;
	}

	void Menu::DropForSpeed()
	{
		constexpr float SAME = 0.001f;
		std::vector<Choice> choices;
		for (const float speed : actions.DemoSpeeds()) {
			Choice choice;
			choice.text = SpeedText(speed) + "x" + (speed == 1 ? " (normal)" : "");
			choice.run = [this, speed] {
				actions.SetDemoSpeed(speed);
				return std::string();
			};
			choice.chosen = std::abs(speed - actions.DemoSpeed()) < SAME;
			choices.push_back(std::move(choice));
		}
		OpenDrop("Demo speed", std::move(choices));
	}

	bool Menu::RightClick()
	{
		if (!Active() || Typing() || ordering || dragged >= 0 || moving || moving_buttons || seeking || scrolled || resized.held)
			return false;
		const bool closed = !std::exchange(drop, {}).choices.empty();
		if (guide_area.Has(mouse_x, mouse_y))
			return false;
		const auto piece = PointedPiece();
		// The player's own menus have more than that for their buttons.
		if (!piece || piece->what != Piece::OWN)
			for (const auto& button : piece ? detached_buttons : buttons)
				if (IsSpeed(button.action) && button.own < 0 && button.area.Has(mouse_x, mouse_y)) {
					DropForSpeed();
					return true;
				}
		if (piece)
			return RightClickPiece(Piece(*piece)) || closed;
		return (open && RightClickRow()) || closed;
	}

	bool Menu::RightClickPiece(const Piece& piece)
	{
		if (piece.what == Piece::OWN) {
			const auto found = std::find_if(detached_buttons.begin(), detached_buttons.end(), [&](const Button& button) {
				return button.own == piece.own && button.area.Has(mouse_x, mouse_y);
			});
			DropForOwn(piece.own, found == detached_buttons.end() || found->action == MenuAction::ADD_TO_OWN ? MenuAction::NONE : found->action);
			return true;
		}
		const auto& list = demo_list;
		if (piece.what != Piece::DEMOS || !list.area.Has(mouse_x, mouse_y))
			return false;
		const int row = list.first + (static_cast<int>(mouse_y) - list.area.y) / row_height;
		if (row >= list.count)
			return false;
		demo_setting = row;
		DropForDemo(true);
		return true;
	}

	bool Menu::RightClickRow()
	{
		const bool has_cameras = tab == MenuTab::CAMERAS || tab == MenuTab::PATH;
		if (has_cameras && (name_list.area.Has(mouse_x, mouse_y) || (settings.empty() && setting_list.area.Has(mouse_x, mouse_y)))) {
			const int row = name_list.first + (static_cast<int>(mouse_y) - name_list.area.y) / row_height;
			if (!name_list.area.Has(mouse_x, mouse_y) || row >= static_cast<int>(cameras.size())) {
				DropForList();
				return true;
			}
			// On that page, the buttons are for the kinds.
			if (page != MenuPage::MAIN)
				ShowPage(MenuPage::MAIN);
			SelectCamera(row);
			DropForCamera();
			return true;
		}
		if (tab == MenuTab::SAVES && name_list.area.Has(mouse_x, mouse_y)) {
			const int row = name_list.first + (static_cast<int>(mouse_y) - name_list.area.y) / row_height;
			const auto names = Names();
			std::vector<MenuAction> some = { MenuAction::SAVE_NEW, MenuAction::SAVES_FOLDER };
			std::string title = "Saves";
			if (row < static_cast<int>(names.size()) && names[row].find_first_of("+-") != names[row].find_first_not_of(' ')) {
				ClickName(row);
				title = actions.NameOfSave();
				some = { MenuAction::LOAD_SAVE, MenuAction::SAVE_OVER, MenuAction::RENAME_SAVE, MenuAction::DELETE_SAVE };
			}
			OpenDrop(title, Choices(some, false));
			return true;
		}
		const auto row = std::find_if(rows.begin(), rows.end(), [&](const Row& row) { return row.area.Has(mouse_x, mouse_y); });
		if (row == rows.end() || row->setting >= static_cast<int>(settings.size()))
			return false;
		setting = row->setting;
		if (ShowsDemos()) {
			// The small menu has the same list.
			if (demos_detached) {
				RefreshDemos(true);
				demo_setting = setting;
			}
			DropForDemo(false);
			return true;
		}
		const auto& clicked = settings[setting];
		if (page == MenuPage::KINDS) {
			OpenDrop(clicked.name, Choices({ MenuAction::ADD, MenuAction::REMOVE }, false));
			return true;
		}
		const int own_row = page == MenuPage::MENU_OPTIONS ? places[setting] - own_start : -1;
		if (own_row >= 0 && own_row < static_cast<int>(own_rows.size()) && own_rows[own_row].what == OwnRow::PRESET) {
			DropForPreset(clicked.name);
			return true;
		}
		// Only for what has more than one value. New keys and other things that a click starts have none.
		if (places[setting] >= 0 && (clicked.slider || clicked.max > clicked.min) && (page != MenuPage::KEYS || key_rows[places[setting]].what == KeyRow::IN_GAME))
			Step(setting, -1);
		return true;
	}

	void Menu::ClickDrop()
	{
		int clicked = -1;
		for (size_t i = 0; i < drop_places.size() && i < drop.choices.size(); ++i)
			if (drop_places[i].Has(mouse_x, mouse_y))
				clicked = static_cast<int>(i);
		if (clicked < 0) {
			// Its top doesn't do anything.
			if (!drop_area.Has(mouse_x, mouse_y)) {
				drop = {};
				opened_for_naming = false;
			}
			return;
		}
		Choose(clicked);
	}

	void Menu::Choose(int clicked)
	{
		if (!drop.choices[clicked].enabled)
			return;
		// This can open another one.
		auto old = std::exchange(drop, {});
		actions.Asked();
		usage::Button(old.choices[clicked].action, "right click list");
		const auto text = old.choices[clicked].run();
		if (!text.empty() && open)
			message = text;
		else if (!text.empty())
			actions.Tell(text);
		if (!actions.Asked() || !drop.choices.empty())
			return;
		old.asked = clicked;
		drop = std::move(old);
	}

	void Menu::DrawDrop(Canvas& canvas)
	{
		if (drop.choices.empty())
			return;
		const auto names = actions.Cameras();
		const int selected = actions.Selected();
		if (drop.camera != (selected < static_cast<int>(names.size()) ? names[selected] : "")) {
			drop = {};
			return;
		}
		const int count = static_cast<int>(drop.choices.size());
		// With many of them, there's more than one column.
		const int fits = std::max((canvas.height - 2 * GAP) / row_height - 1, 1);
		const int columns = (count + fits - 1) / fits, lines = (count + columns - 1) / columns;
		int column = canvas.TextWidth("Click again");
		std::vector<std::string> keys;
		for (const auto& choice : drop.choices) {
			if (drop.numbers)
				keys.push_back(std::to_string(keys.size() + 1));
			else
				keys.push_back(choice.action == MenuAction::NONE || ActionName(choice.action).empty() ? "" : ButtonKey(choice.action));
			column = std::max(column, canvas.TextWidth(choice.text) + (keys.back().empty() ? 0 : 2 * GAP + canvas.TextWidth(keys.back())));
		}
		column = std::max(column + 2 * GAP, std::min(canvas.TextWidth(drop.title), canvas.TextWidth("The name of a longer demo")) / columns + 2 * GAP);
		column = std::min(column, (canvas.width - 2 * GAP) / columns);
		const int width = columns * column, height = (lines + 1) * row_height + 4;
		if (drop.numbers && !panel.Has(mouse_x, mouse_y) && drop_places.empty()) {
			drop.x = panel.x + (panel.width - width) / 2.0f;
			drop.y = panel.y + (panel.height - height) / 2.0f;
		}
		drop_area = { Clamp(static_cast<int>(drop.x), 0, std::max(canvas.width - width, 0)), Clamp(static_cast<int>(drop.y), 0, std::max(canvas.height - height, 0)), width, height };
		const auto& area = drop_area;
		DrawPopup(canvas, area);
		canvas.Text(area.x + GAP, area.y + 4, Fit(canvas, drop.title, area.width - 2 * GAP), ACCENT);
		canvas.Fill({ area.x + GAP, area.y + row_height - 1, area.width - 2 * GAP, 1 }, { 1, 1, 1, 0.2f });
		drop_places.clear();
		for (int i = 0; i < count; ++i) {
			const auto& choice = drop.choices[i];
			const Area place{ area.x + i / lines * column, area.y + 2 + (i % lines + 1) * row_height, column, row_height };
			const bool asks = i == drop.asked;
			const bool hover = Active() && place.Has(mouse_x, mouse_y);
			if (hover && choice.action != MenuAction::NONE)
				hovered = choice.action;
			if (asks || (hover && choice.enabled))
				canvas.Fill(place, asks ? SELECTED : HOVER);
			const int room = column - 2 * GAP - (keys[i].empty() ? 0 : canvas.TextWidth(keys[i]) + GAP);
			canvas.Text(place.x + GAP, place.y + 4, asks ? "Click again" : Fit(canvas, choice.text, room), !choice.enabled ? DISABLED : asks || choice.chosen ? ACCENT : WHITE);
			canvas.Text(place.x + column - GAP - canvas.TextWidth(keys[i]), place.y + 4, keys[i], choice.enabled ? GRAY : DISABLED);
			drop_places.push_back(place);
		}
	}
}
