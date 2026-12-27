#include "help.hpp"

namespace camera
{
	std::string ActionHelp(MenuAction action, MenuPage page)
	{
		const bool kinds = page == MenuPage::KINDS, switching = page == MenuPage::AUTO;
		switch (action) {
		case MenuAction::FREECAM: return "Fly around with a temporary camera. Your view comes back when you stop.";
		case MenuAction::SWITCH: return "Switches the whole screen between your view and the view of the camera.";
		case MenuAction::NEXT: return "Selects the next camera in the list.";
		case MenuAction::RECORD: return "Records what the camera sees to a video. Use it again to stop.";
		case MenuAction::PICTURE: return "Hides or shows the view of the camera.";
		case MenuAction::HIDE_HUD: return "Hides or shows your HUD, such as health and ammo.";
		case MenuAction::ADD:
			return kinds ? "Adds a camera of the selected kind where you are." : "Lets you choose a kind of camera, and adds it where you are.";
		case MenuAction::PLACE: return "Puts a new camera where you are, or where the freecam is while you fly it.";
		case MenuAction::CONTROL: return "Fly the selected camera to another place. One that follows you comes back after that.";
		case MenuAction::TURN: return "Your mouse turns the camera around what it follows, and you can still move.";
		case MenuAction::AUTO: return "Settings for when the next camera gets selected by itself.";
		case MenuAction::MOMENT: return "While a demo plays, this camera always gets selected at this time from now on.";
		case MenuAction::SETTINGS: return "Goes back to the settings of the camera.";
		case MenuAction::RENAME: return "Gives the selected camera another name.";
		case MenuAction::REMOVE:
			return kinds ? "Removes the selected kind, if it's one of yours." : "Removes the selected camera from this map.";
		case MenuAction::LOCK: return "A locked camera can't be moved or removed until you unlock it.";
		case MenuAction::SAVE_ALL: return "Saves all cameras of this map to a file.";
		case MenuAction::LOAD_ALL: return "Gets back all cameras that you saved for this map.";
		case MenuAction::DEFAULTS:
			return switching ? "Gives this camera the switching settings of new cameras." : "Gives this camera the settings that new cameras have.";
		case MenuAction::MAKE_DEFAULT:
			return switching ? "New cameras get the switching settings of this camera." : "New cameras get the settings of this camera.";
		case MenuAction::PATH_ADD: return "Adds a point to the path, where the camera is, or the freecam while you fly it.";
		case MenuAction::PATH_SET: return "Moves the selected point to where the camera is, or the freecam while you fly it.";
		case MenuAction::PATH_REMOVE: return "Removes the selected point from the path.";
		case MenuAction::PATH_PLAY: return "The camera moves along its path. Use it again to stop.";
		case MenuAction::PATH_CLEAR: return "Removes all points of the path.";
		case MenuAction::PLAY: return "Plays the selected demo, or opens the selected folder.";
		case MenuAction::PLAY_FOLDER: return "Plays all demos of the selected folder in a row. With a demo, it starts there. Use it again to stop.";
		case MenuAction::PREVIOUS_DEMO: return "Plays the previous demo of the folder that plays.";
		case MenuAction::NEXT_DEMO: return "Plays the next demo of the folder that plays.";
		case MenuAction::DEMO_PAUSE: return "Pauses the demo, and goes on when you use it again.";
		case MenuAction::DEMO_BACK: return "Goes back in the demo. The options have the number of seconds.";
		case MenuAction::DEMO_FORWARD: return "Goes forward in the demo. The options have the number of seconds.";
		case MenuAction::RECORD_DEMO: return "Records what you play to a demo. Use it again to stop.";
		case MenuAction::DETACH: return "Moves these buttons out of the menu, so that they stay on the screen, or back into it.";
		case MenuAction::DETACH_CONTROLS: return "Moves the buttons that every tab has out of the menu, so that they stay on the screen, or back into it.";
		case MenuAction::DETACH_DEMOS: return "A small menu with the demos stays on the screen, or goes away again.";
		default: return "";
		}
	}
}
