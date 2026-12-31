// What the pages of the menu need from the game.
#pragma once

#include <functional>

#include "menu.hpp"
#include "plugin.hpp"

namespace camera
{
	// A setting or something else in the menu.
	struct Row
	{
		std::string name;
		bxt_cvar* cvar;
		float min, max, step;
		// Otherwise there are these to choose from.
		std::vector<std::string> values;
		int value = 0;
		std::function<std::string(int)> choose;
		// Only for the list of demos.
		std::vector<std::string> columns = {};
		Setting::Folder folder = Setting::Folder::NO;
		std::function<std::string()> play_folder = {};
		std::string help = {}; // What it does, while the mouse is over it or it's selected.
		// For a slider without a variable.
		float number = 0;
		std::function<std::string(float)> set_number = {};
		bool plays = false; // The demo that plays now.
		std::string part = {}; // Of its page, see Setting.
		std::string group = {}; // The same.
		std::string path = {}; // Of a demo, see Setting.
		Show show = Show::SIMPLE;
		bool info = false; // Only to read.
		bool own = false; // See Setting.
	};
	// The same row with its explanation.
	Row With(Row row, const std::string& help, Show show = Show::SIMPLE);

	// Returns what the command prints.
	std::string RunCommand(bxt_command_fn command, std::vector<const char*> args = {});
	// Adds rows to a page as a part of it.
	void AddPart(std::vector<Row>& page, const std::string& name, std::vector<Row> rows);
	Row Switch(const char* name, bxt_cvar* cvar, const char* off = "Off", const char* on = "On");

	// The part of the menu in one tab. The functions are the same as in MenuActions.
	struct MenuPart
	{
		virtual ~MenuPart() = default;
		virtual std::vector<Row> Main() = 0;
		virtual std::vector<Row> Options() = 0;
		virtual std::vector<Row> Defaults() { return {}; }
		virtual std::vector<Row> Kinds() { return {}; }
		virtual bool Enabled(MenuAction action) = 0;
		virtual std::string Text(MenuAction action) = 0;
		virtual bool IsOn(MenuAction) { return false; }
		virtual std::string Run(MenuAction action) = 0;
	};
	MenuPart& CameraPart();
	// The menu keeps this style for a camera that follows nothing yet.
	void KeepFollowMode(const PlacedCamera& camera, Follow::Mode mode);
	// "models/zombie.mdl" is "zombie".
	std::string ModelText(const std::string& model);
	// Every frame. A camera can wait until the player aims at what it should follow. Returns what to tell the player.
	std::string UpdateAiming();
	MenuPart& PathPart();
	MenuPart& DemoPart();
	MenuPart& SavesPart();
	// The rows of the tree with the saves, and the selected one or -1.
	std::vector<std::string> SaveNames();
	int SelectedSaveName();
	void ClickSave(int name);
	void MoveSave(int direction);
	std::string NameOfSave();
	std::vector<std::string> SaveChoices();
	std::string SaveNew(int choice, const std::string& name);
	std::string DefaultSaveName(int choice);
	std::string RenameSelectedSave(const std::string& name);
	// For what needs two clicks. Returns true for the second one.
	bool Sure(const std::string& what);
	// The same as in MenuActions.
	std::vector<DemoFile> AllDemos();
	void ReadDemos();
	int ShowDemo(const std::string& name);
	bool DemoAsked();
	std::string RenameDemo(const std::string& path, const std::string& name);
	std::string DeleteDemo(const std::string& path);
}
