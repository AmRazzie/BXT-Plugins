#include "help.hpp"

namespace camera
{
	std::string ActionHelp(MenuAction action, MenuPage page)
	{
		const bool kinds = page == MenuPage::KINDS;
		switch (action) {
		case MenuAction::FREECAM: return "Fly around with a temporary camera. Your view comes back when you stop.";
		case MenuAction::SWITCH: return "Switches the whole screen between your view and the view of the camera.";
		case MenuAction::GRID: return "Splits your screen between up to four cameras. Click a view to select its camera.";
		case MenuAction::NEXT: return "Selects the next camera in the list.";
		case MenuAction::PREVIOUS: return "Selects the camera before this one in the list.";
		case MenuAction::RECORD: return "Records what the camera sees to a video. Use it again to stop.";
		case MenuAction::PICTURE: return "Hides or shows the view of the camera.";
		case MenuAction::HIDE_HUD: return "Hides or shows your HUD, such as health and ammo.";
		case MenuAction::ADD:
			return kinds ? "Adds a camera with the selected preset where you are." : "Lets you choose a preset for the camera, and adds it where you are.";
		case MenuAction::PLACE: return "Adds a camera with the preset that you chose last, without asking. While you fly, it stays there and you fly on.";
		case MenuAction::CONTROL: return "Fly the selected camera to another place. One that follows you comes back after that.";
		case MenuAction::TURN: return "Your mouse turns the camera around what it follows, and you can still move.";
		case MenuAction::AUTO: return "Settings for when the next camera gets selected by itself.";
		case MenuAction::MOMENT: return "While a demo plays, this camera always gets selected at this time from now on.";
		case MenuAction::SETTINGS: return "Goes back to the settings of the camera.";
		case MenuAction::RENAME: return "Gives the selected camera another name.";
		case MenuAction::REMOVE:
			return kinds ? "Removes the selected preset, which is one of yours." : "Removes the selected camera from this map.";
		case MenuAction::LOCK: return "A locked camera can't be moved or removed until you unlock it.";
		case MenuAction::UNDO: return "Takes back your last change to the cameras and their campaths. You can go back many steps.";
		case MenuAction::SAVE_NEW: return "Saves all cameras with their settings and campaths under a new name.";
		case MenuAction::LOAD_SAVE: return "Replaces the cameras with the ones of a save. The tab for saves has the list.";
		case MenuAction::SAVE_OVER: return "Replaces the selected save with the cameras that are here now.";
		case MenuAction::RENAME_SAVE: return "Gives the selected save another name.";
		case MenuAction::DELETE_SAVE: return "Moves the selected save to the recycle bin of Windows. It asks for a second click.";
		case MenuAction::SAVES_FOLDER: return "Opens the folder with the selected save in Windows.";
		case MenuAction::DEFAULTS: return "Gives this camera the default settings for following. They are in the options.";
		case MenuAction::MAKE_DEFAULT: return "The settings for following of this camera become the default settings for new cameras.";
		case MenuAction::PATH_ADD: return "Adds a point to the campath, where the camera is, or the freecam while you fly it.";
		case MenuAction::PATH_SET: return "Moves the selected point to where the camera is, or the freecam while you fly it.";
		case MenuAction::PATH_REMOVE: return "Removes the selected point from the campath.";
		case MenuAction::PATH_PLAY: return "The camera moves along its campath. Use it again to stop.";
		case MenuAction::PATH_CLEAR: return "Removes all points of the campath.";
		case MenuAction::PLAY: return "Plays the selected demo, or opens the selected folder.";
		case MenuAction::PLAY_FOLDER: return "Plays all demos of the selected folder in a row. With a demo, it starts there. Use it again to stop.";
		case MenuAction::PREVIOUS_DEMO: return "Plays the previous demo of the folder that plays.";
		case MenuAction::NEXT_DEMO: return "Plays the next demo of the folder that plays.";
		case MenuAction::DEMO_PAUSE: return "Pauses the demo, and goes on when you use it again.";
		case MenuAction::DEMO_BACK: return "Goes back in the demo. The options have the number of seconds.";
		case MenuAction::DEMO_FORWARD: return "Goes forward in the demo. The options have the number of seconds.";
		case MenuAction::DEMO_SLOWER: return "Plays the demo slower. Sounds keep their normal speed.";
		case MenuAction::DEMO_SPEED: return "How fast the demo plays. Click it for the normal speed, or right click to choose one.";
		case MenuAction::DEMO_FASTER: return "Plays the demo faster. Sounds keep their normal speed.";
		case MenuAction::OPEN_FOLDER: return "Opens the folder of the game in Windows, so that you can add demos. New ones are in the list when you come back.";
		case MenuAction::RECORD_DEMO: return "Records what you play to a demo. Use it again to stop.";
		case MenuAction::GUIDE: return "Shows you the most important things again, while you try them.";
		case MenuAction::SIMPLE: return "Changes between the settings of a camera that most people need and all of them.";
		case MenuAction::DETACH: return "Pins these buttons on your screen, so that they stay there while the menu is closed. Click it again to put them back.";
		case MenuAction::DETACH_CONTROLS: return "Pins the buttons that every tab has on your screen. Click it again to put them back.";
		case MenuAction::DETACH_DEMOS: return "Pins a small menu with the demos on your screen. Click it again to put it back.";
		case MenuAction::RENAME_DEMO: return "Gives this demo another name. Cameras that belong to it stay with it.";
		case MenuAction::DELETE_DEMO: return "Moves this demo to the recycle bin of Windows. It asks for a second click.";
		case MenuAction::ADD_TO_OWN: return "This menu is still empty. Click here to choose what it should have.";
		case MenuAction::HIDE_OWN: return "Hides this menu. The options for the menu show it again, under \"Your menus\".";
		default: return "";
		}
	}
}
