// The menus that the player builds, and the presets of everything that is pinned.

#include "actions.hpp"
#include "layout.hpp"
#include "style.hpp"

#include <algorithm>
#include <cctype>

namespace camera
{
	namespace
	{
		constexpr int MOST_IN_A_ROW = 12;

		std::string Quoted(const std::string& text)
		{
			return "\"" + text + "\"";
		}
	}

	void Menu::SaveOwn()
	{
		chosen_own = Clamp(chosen_own, 0, std::max(static_cast<int>(own.size()) - 1, 0));
		actions.SetOwnMenus(OwnMenusText(own));
	}

	std::vector<MenuAction> Menu::ButtonsOfOwn(int menu) const
	{
		std::vector<MenuAction> some;
		if (menu < 0 || menu >= static_cast<int>(own.size()))
			return some;
		for (const auto& name : own[menu].buttons) {
			// It can be from a newer version.
			const auto action = ActionNamed(name);
			if (action != MenuAction::NONE && !Has(some, action))
				some.push_back(action);
		}
		return some;
	}

	Menu::Piece Menu::OwnPiece(Canvas& canvas, int menu) const
	{
		Piece piece;
		piece.what = Piece::OWN;
		piece.own = menu;
		const int count = std::max(static_cast<int>(ButtonsOfOwn(menu).size()), 1), button = (ButtonsWidth(canvas) - 2 * GAP) / COLUMNS;
		const int room = std::max((canvas.width - 4 * GAP) / button, 1);
		piece.columns = Clamp(own[menu].columns, 1, std::min(count, room));
		const auto high = [&] { return 3 * GAP + row_height - 4 + (count + piece.columns - 1) / piece.columns * (row_height + 4); };
		while (piece.columns < std::min(count, room) && high() > canvas.height - 2 * GAP)
			++piece.columns;
		piece.area.width = piece.columns * button - 4 + 2 * GAP;
		piece.area.height = high();
		return piece;
	}

	std::string Menu::UniqueName(const std::string& name, int except) const
	{
		const auto taken = [&](const std::string& other) {
			for (int i = 0; i < static_cast<int>(own.size()); ++i)
				if (i != except && own[i].name == other)
					return true;
			return false;
		};
		auto result = name;
		for (int number = 2; taken(result); ++number)
			result = name + " " + std::to_string(number);
		return result;
	}

	std::string Menu::RemoveOwnButton(int menu, MenuAction button)
	{
		if (menu >= static_cast<int>(own.size()))
			return "";
		auto& names = own[menu].buttons;
		names.erase(std::remove(names.begin(), names.end(), ActionName(button)), names.end());
		SaveOwn();
		return "Removed " + Quoted(ActionText(button)) + " from " + Quoted(own[menu].name) + ".";
	}

	void Menu::DropForOwn(int menu, MenuAction button)
	{
		if (menu >= static_cast<int>(own.size()))
			return;
		chosen_own = menu;
		std::vector<Choice> choices;
		if (button == MenuAction::DEMO_SLOWER || button == MenuAction::DEMO_SPEED || button == MenuAction::DEMO_FASTER)
			choices.push_back({ "Choose the speed", [=] {
				DropForSpeed();
				return std::string();
			} });
		if (button != MenuAction::NONE)
			choices.push_back({ "Remove " + Quoted(ActionText(button)), [=] { return RemoveOwnButton(menu, button); } });
		choices.push_back({ "Add a button", [=] {
			DropForAdding(menu);
			return std::string();
		} });
		// These need the keys or the whole menu.
		if (open) {
			choices.push_back({ "Change the order", [=] { return EditOrder(); } });
			choices.push_back({ "Rename this menu", [=] {
				chosen_own = menu;
				StartNaming(Naming::OWN_MENU, own[menu].name);
				return std::string();
			} });
		}
		choices.push_back({ "Hide this menu", [=] {
			own[menu].shown = false;
			SaveOwn();
			return Quoted(own[menu].name) + " is hidden. The options for the menu show it again.";
		} });
		choices.push_back({ "Delete this menu", [=] {
			const auto name = own[menu].name;
			OpenDrop("Delete " + Quoted(name) + "?", {
				{ "Keep it", [] { return std::string(); } },
				{ "Delete it", [=] {
					if (menu < static_cast<int>(own.size()) && own[menu].name == name)
						own.erase(own.begin() + menu);
					SaveOwn();
					return "Deleted " + Quoted(name) + ".";
				} },
			});
			return std::string();
		} });
		OpenDrop(own[menu].name, choices);
	}

	void Menu::DropForAdding(int menu)
	{
		if (menu >= static_cast<int>(own.size()))
			return;
		std::vector<Choice> choices;
		const auto there = ButtonsOfOwn(menu);
		for (const auto action : ForOwnMenus()) {
			if (Has(there, action))
				continue;
			choices.push_back({ ActionText(action), [=] {
				own[menu].buttons.push_back(ActionName(action));
				SaveOwn();
				// The list stays there, for the next one.
				const float x = drop_area.x + 0.5f, y = drop_area.y + 0.5f;
				DropForAdding(menu);
				drop.x = x;
				drop.y = y;
				return std::string();
			} });
		}
		OpenDrop("Add to " + Quoted(own[menu].name), choices);
	}

	void Menu::DropForPreset(const std::string& name)
	{
		OpenDrop(name, {
			{ "Load it", [=] {
				const auto wrong = actions.LoadPreset(name);
				return wrong.empty() ? "Loaded " + Quoted(name) + "." : wrong;
			} },
			{ "Replace it with what is pinned now", [=] {
				const auto wrong = actions.SavePreset(name);
				return wrong.empty() ? "Saved " + Quoted(name) + "." : wrong;
			} },
			{ "Delete it", [=] {
				OpenDrop("Delete " + Quoted(name) + "?", {
					{ "Keep it", [] { return std::string(); } },
					{ "Delete it", [=] {
						const auto wrong = actions.RemovePreset(name);
						return wrong.empty() ? "Deleted the preset " + Quoted(name) + "." : wrong;
					} },
				});
				return std::string();
			} },
		});
	}

	void Menu::AddOwnRows(std::vector<Setting>& all, std::vector<OwnRow>& what)
	{
		what.clear();
		std::string part = "Your menus";
		const auto add = [&](const std::string& name, const std::string& text, OwnRow row, const std::string& help) -> Setting& {
			Setting setting;
			setting.name = name;
			setting.text = text;
			setting.slider = false;
			setting.max = 0;
			setting.part = part;
			setting.help = help;
			all.push_back(setting);
			what.push_back(row);
			return all.back();
		};
		add("New menu", "Make one", { OwnRow::NEW }, "A menu with only the buttons that you want. It stays on your screen, also next to the other pinned ones.");
		if (!own.empty()) {
			chosen_own = Clamp(chosen_own, 0, static_cast<int>(own.size()) - 1);
			const auto& menu = own[chosen_own];
			auto& choose = add("Menu", menu.name, { OwnRow::CHOOSE }, "The rows below are for this one. Click for the next one.");
			choose.value = static_cast<float>(chosen_own);
			choose.max = static_cast<float>(own.size() - 1);
			add("Name", "Rename", { OwnRow::RENAME }, "Gives this menu another name.");
			auto& shown = add("On the screen", menu.shown ? "Shown" : "Hidden", { OwnRow::SHOWN }, "A hidden menu stays saved here.");
			shown.value = menu.shown;
			shown.max = 1;
			auto& columns = add("Buttons in a row", std::to_string(menu.columns), { OwnRow::COLUMNS }, "You can also drag the edges of the menu.");
			columns.slider = true;
			columns.value = static_cast<float>(menu.columns);
			columns.min = 1;
			columns.max = MOST_IN_A_ROW;
			add("Add a button", "Choose from a list", { OwnRow::ADD }, "You can also right click the menu on the screen.");
			const auto some = ButtonsOfOwn(chosen_own);
			for (size_t i = 0; i < some.size(); ++i)
				add(ActionText(some[i]), "Remove", { OwnRow::BUTTON, static_cast<int>(i) }, "Takes this button out of the menu. \"Order of buttons\" lets you drag them.");
			add("This menu", "Delete", { OwnRow::REMOVE }, "Deletes the whole menu.");
		}
		part = "Presets";
		add("What is pinned now", "Save as a preset", { OwnRow::SAVE_PRESET }, "Remembers all pinned and own menus, with their places and sizes.");
		const auto presets = actions.Presets();
		for (size_t i = 0; i < presets.size(); ++i)
			add(presets[i], "Load", { OwnRow::PRESET, static_cast<int>(i) }, "Shows what was pinned when you saved it. Right click it to replace or delete it.");
	}

	std::string Menu::SetOwnRow(const OwnRow& row, float value)
	{
		const bool any = chosen_own < static_cast<int>(own.size());
		if (!any && row.what != OwnRow::NEW && row.what != OwnRow::SAVE_PRESET && row.what != OwnRow::PRESET)
			return "";
		switch (row.what) {
		case OwnRow::NEW: StartNaming(Naming::NEW_MENU, ""); break;
		case OwnRow::CHOOSE: chosen_own = static_cast<int>(value); break;
		case OwnRow::RENAME: StartNaming(Naming::OWN_MENU, own[chosen_own].name); break;
		case OwnRow::SHOWN:
			own[chosen_own].shown = value > 0;
			SaveOwn();
			break;
		case OwnRow::COLUMNS:
			own[chosen_own].columns = static_cast<int>(value);
			SaveOwn();
			break;
		case OwnRow::ADD: DropForAdding(chosen_own); break;
		case OwnRow::BUTTON: {
			const auto some = ButtonsOfOwn(chosen_own);
			return row.which < static_cast<int>(some.size()) ? RemoveOwnButton(chosen_own, some[row.which]) : "";
		}
		case OwnRow::REMOVE: {
			DropForOwn(chosen_own, MenuAction::NONE);
			// Its last one asks if the player is sure.
			const auto remove = drop.choices.back().run;
			return remove();
		}
		case OwnRow::SAVE_PRESET: StartNaming(Naming::PRESET, ""); break;
		case OwnRow::PRESET: {
			const auto presets = actions.Presets();
			if (row.which >= static_cast<int>(presets.size()))
				return "";
			const auto wrong = actions.LoadPreset(presets[row.which]);
			return wrong.empty() ? "Loaded " + Quoted(presets[row.which]) + "." : wrong;
		}
		}
		return "";
	}

	std::string Menu::ConfirmName()
	{
		switch (naming) {
		case Naming::KIND: return actions.SaveKind(typed);
		case Naming::DEMO: {
			const auto wrong = actions.RenameDemo(named_demo, typed);
			if (!wrong.empty())
				return wrong;
			const auto folder = named_demo.substr(0, named_demo.rfind('/') + 1);
			Refresh();
			const int row = actions.ShowDemo(folder + typed);
			Refresh();
			if (tab == MenuTab::DEMOS && row >= 0)
				ShowPlace(row);
			return "";
		}
		case Naming::NEW_MENU: {
			OwnMenu menu;
			menu.name = UniqueName(typed, -1);
			// Not on top of the other new ones.
			constexpr float STEP = 0.06f;
			menu.x = menu.y = 0.1f + STEP * (own.size() % 10);
			own.push_back(menu);
			chosen_own = static_cast<int>(own.size()) - 1;
			SaveOwn();
			return "";
		}
		case Naming::OWN_MENU:
			if (chosen_own < static_cast<int>(own.size())) {
				own[chosen_own].name = UniqueName(typed, chosen_own);
				SaveOwn();
			}
			return "";
		case Naming::PRESET: return actions.SavePreset(typed);
		case Naming::NEW_SAVE: return actions.SaveNew(save_choice, typed);
		case Naming::SAVE: return actions.RenameSave(typed);
		default: return actions.Rename(typed);
		}
	}
}
