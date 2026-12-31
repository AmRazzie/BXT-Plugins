// The cameras in the game.
#pragma once

#include <array>
#include <map>
#include <optional>
#include <set>

#include "cameras.hpp"
#include "follow.hpp"
#include "level_draw.hpp"
#include "plugin.hpp"
#include "saved.hpp"
#include "setups.hpp"

namespace camera
{
	// For each map, so the cameras are still there after loading a save or coming back to the map.
	extern std::map<std::string, CameraList> cameras;
	// The selected camera of this map, or nullptr.
	PlacedCamera* Selected();
	// The same, but it tells the player if there's none.
	PlacedCamera* FindCamera();
	// The one whose view is shown: the freecam while there is one, or otherwise the selected camera.
	PlacedCamera* ViewedCamera();

	// The demo that plays now, or an empty text.
	std::string CurrentDemo();
	Belongs UsedBelongs(); // For new cameras.
	// After a demo got another name. Returns false if its saves couldn't be changed.
	bool MoveSaves(const std::string& old_demo, const std::string& new_demo);
	// These aren't in a list now, because their demo doesn't play or is on another map.
	extern std::vector<PlacedCamera> unused_cameras;
	PlacedCamera FromFile(const SavedCamera& camera);
	// In the list of this map, from 0. The view shows its name if the player did this.
	void SelectCamera(int number, bool show_name = true);
	// Where the player looks from, and selects it. Without a name, it gets a number. Returns nullptr if that's not possible, and
	// tells why.
	PlacedCamera* AddHere(std::string name);
	bool IsLocked(const PlacedCamera* camera); // Also tells the player.
	std::string FollowText(const Follow& follow); // Such as "moves behind the player".
	SavedCamera ToSaved(const std::string& name, const PlacedCamera& camera, bool used = true);
	// What the file doesn't have stays as it is.
	void ApplySettings(const SavedCamera& from, PlacedCamera& camera);

	// A preset for new cameras, which has nothing to do with the presets of pinned menus. Some are always there, and the
	// others are in a file.
	struct Kind
	{
		std::string name, text; // The text tells what it does.
		SavedCamera camera; // Only its settings, with a field of view of 0 if it has none.
		bool own; // From the file.
	};
	void OpenKinds();
	std::vector<Kind> Kinds();
	std::vector<Command> KindCommands();
	void BXT_CALL AddKindCommand(bxt_plugin*, int argc, const char* const* argv, void*);
	void BXT_CALL PlaceLastCommand(bxt_plugin*, int, const char* const*, void*); // The preset that was chosen last.
	void BXT_CALL SaveKindCommand(bxt_plugin*, int argc, const char* const* argv, void*);
	void BXT_CALL RemoveKindCommand(bxt_plugin*, int argc, const char* const* argv, void*);

	extern bool whole_screen; // The camera's picture covers the player's view.
	extern double selected_at; // For showing the name of the camera.
	extern double orbit_at; // When the mouse started to turn it.

	// This camera follows the next thing that the player aims at, while it's selected. Returns what to tell the player.
	std::string WaitForAim(const PlacedCamera& camera, Follow::Mode mode);

	// The player's view in the last frame.
	extern Place player_view;
	extern Vec3 player_head; // The same, but it's also right in third person.
	extern float player_feet;
	extern bool player_in_water;

	// Whether the player is on the ground. Depending on the engine, it's -1 or 0 in the air, and 0 can also be the entity that
	// the player stands on.
	extern struct PlayerGround
	{
		int value = 0, least = 1, most = 0;

		void Set(int new_value)
		{
			value = new_value;
			least = std::min(least, value);
			most = std::max(most, value);
		}

		// The value was always the same until now.
		bool Unknown() const { return least >= 0 && (least > 0 || most == 0); }
		bool OnGround() const { return least < 0 ? value >= 0 : value != 0; }
	} player_ground;

	// The engine's variable, if the parameters of V_CalcRefdef() are one and not on the stack.
	extern ref_params_t* engine_params;

	extern double view_seconds; // How long the game went on since the camera was moved.

	// What the camera showed in the last frame, if it showed something.
	extern std::optional<Glide::View> shown;
	extern Follower follower;
	extern int follower_camera; // The camera that it was used for.
	extern std::set<int> visible, last_visible; // The entities that the game gave to the engine in this frame and in the last one.
	extern Glide glide;

	constexpr float START_SECONDS = 0.5f; // For turning to a target that the camera waited for.

	// Every camera has its own of these. The first variable is for the selected camera, and the second one for new cameras.
	struct FollowSetting
	{
		const char* name; // In the file.
		bxt_cvar*& cvar;
		bxt_cvar** standard; // Or nullptr.
		float FollowSettings::*value;
		float min, max;
		bool switching = false; // It's about switching to other cameras and not about following.
		bool path = false; // Or about the path.
	};
	extern const std::vector<FollowSetting> follow_settings;

	// Every camera has its own settings, and variables such as bxt_camera_fov are the ones of the selected camera. This is called before
	// another one gets selected, and in every frame because the map can also change.
	void UpdateSettings();
	FollowSettings DefaultSettings();
	// The same as UpdateSettings(), but the camera's own ones are right and not the variables.
	void ShowSettings();

	// Moves the selected camera right before it's drawn, when everything else is already where it should be.
	void MoveCamera();
	// What is in the middle of this view, or 0. Parts of the level only count if there's nothing else.
	int FindAimed(const Place& from);
	// What the player sees on the screen.
	Place Aim(const PlacedCamera& camera);

	// What the player shoots and throws, such as rockets, bolts and grenades.
	namespace projectiles
	{
		// Once in a frame, before the cameras move.
		void Update(double passed);
		void Forget();
		// Changes it to the next one if this one is gone, or if it lies still and there's a newer one. It's empty if there's none.
		// Returns true if it's another one now.
		bool Choose(Shot& shot);
		// Its yaw is where it flies, because some of them turn around on the way.
		bool Find(const Shot& shot, Target& target);
	}

	// After all views of a frame.
	void EndViews();
	// Between two frames.
	void CheckViews();
	void ForgetView();
	// Tells the view what to draw in the next frame. Returns where the picture is, which can be empty.
	// Adds what to write on the screen, unless it's written into the picture.
	CameraView DrawView(const bxt_screen& screen, std::vector<std::string>& info);
	// The cameras of this map whose views split the screen, or none if there's no grid now. One view alone isn't a grid.
	std::vector<PlacedCamera*> GridCameras();
	void DrawGridNames();
	// The camera whose view in the grid is at this place on the screen, or nullptr.
	PlacedCamera* GridCameraAt(float x, float y);
	// A frame around the view that a click would select.
	void DrawGridPointed();
	// The cameras of the grid start to move again, such as after loading a save.
	void ForgetMovements();
	// Where the grid sees this camera.
	Glide::View ShownOf(const PlacedCamera& camera);

	// Whether the crosshair shows where the player aims in the camera's view, and not the middle.
	bool MovesCrosshair();
	// How many pixels that is to the right and down from the middle of the screen. Returns false if it's behind the camera.
	bool CrosshairOffset(int width, int height, float& x, float& y);
	// While the engine draws the camera's view, to know exactly how it does that.
	void KeepProjection();
	// While this is there, texts that belong to a place in the level are put where the camera of the video sees it.
	struct HudInVideo
	{
		HudInVideo();
		~HudInVideo();
	};
	void HookWorldToScreen();
	// The labels of other plugins belong to places in the level, so every view of a camera gets them where it sees these.
	void ForgetLabelViews();
	// While the engine draws the view of a camera.
	void KeepLabelView();
	// After the HUD. A view over the whole screen already has its labels then.
	void DrawViewLabels();
	std::string AimStatus();

	// A view that the engine drew, and where it puts what's in the level.
	struct LabelView
	{
		CameraView view;
		float matrix[16] = {};
		bool from_engine = false; // Whether the engine's numbers are right for it.
	};
	// While the engine draws the player's view.
	void KeepPlayerView();
	// What the player sees at this place on the screen, or nullptr if that's not known.
	const LabelView* ViewAt(float x, float y);
	bool IsPlayerView(const LabelView& view); // And not the one of a camera.
	// Where this point is on the screen, also outside of the view. Returns false if it's behind.
	bool PlaceInView(const LabelView& from, const Vec3& point, float& x, float& y);

	// The player chooses with the pointer what a camera follows. The menu is closed until then, and comes back.
	namespace pick
	{
		constexpr const char* HINT = "click what the camera should follow. The mouse wheel goes to the next one, and a right click or Esc cancels.";
		// Returns what to tell the player.
		std::string Start(const PlacedCamera& camera, Follow::Mode mode);
		bool Starts(); // From the next frame on.
		bool Active();
		void Begin();
		void Stop();
		bool Possible(); // False if the camera is gone, for example.
		void Step(int direction);
		// The camera follows the entity that has the frame now. Returns what to tell the player, or an empty text if there's none.
		std::string Choose();
		void Draw(Canvas& canvas);
	}

	// A frame with a text above it.
	void DrawNamedFrame(Canvas& canvas, const Area& area, const std::string& text);

	// The cameras and the points of the campath that are drawn in the level can be clicked, and points can be dragged.
	namespace click
	{
		void Press(float x, float y);
		bool Holds(); // The player holds a point.
		void Release();
		// Moves the held point away from the view or closer to it.
		void Wheel(int direction);
		// In every frame. Returns what to tell the player.
		std::string Update();
		// What a click would take.
		void Draw(Canvas& canvas);
	}

	// Whether the camera sees the player now, or would if it was selected.
	bool SeesPlayer(const PlacedCamera& camera);

	// Selects the next camera without the player. At a moment of a demo, that's the camera with this moment.
	namespace auto_switch
	{
		// Otherwise, every camera has its own way: after some seconds, some seconds after it saw the player for the first time,
		// or when the player is out of its view.
		// At the end of its path is another way.
		enum class When { NEVER, TIME, SEEN, VIEW, PATH };
		bool On(); // For all cameras.
		// Before the camera is moved in a frame.
		void Update(double passed);
		// A demo plays from its start, also to go back in it.
		void DemoStarted();
		// In every frame, also on maps without cameras. Then the first camera of every map is selected.
		void CheckStart();
		// What it waits for, for bxt_camera_status.
		std::string Status();
		std::string LastSwitches();
		// Gives the settings of the selected camera to the other ones of the map.
		void BXT_CALL CopyCommand(bxt_plugin*, int, const char* const*, void*);

		constexpr size_t MOST_MOMENTS = 100;
		std::string MomentText(double time);
		// The nearest one if it isn't further away than this. Returns false if there's none.
		bool RemoveMoment(PlacedCamera& camera, double time, double most_away);
		void BXT_CALL MomentCommand(bxt_plugin*, int argc, const char* const* argv, void*);
		void BXT_CALL RemoveMomentCommand(bxt_plugin*, int argc, const char* const* argv, void*);
	}

	// Lines that show where a camera is and what it sees. The length is up to the end of its cone.
	void AddCone(std::vector<float>& lines, const PathPoint& camera, float length);
	constexpr float CONE_LENGTH = 64;
	// The corners of what it sees, at the end of its cone.
	std::array<Vec3, 4> ConeCorners(const PathPoint& camera, float length);
	// The cameras whose cones are drawn.
	struct DrawnCamera
	{
		int id;
		std::string name;
		PathPoint at;
		bool selected;
	};
	std::vector<DrawnCamera> DrawnCameras(bool in_picture);
	// The cones of the cameras on this map that the player wants to see, but not the one whose view this is.
	std::vector<LevelLines> CameraCones(bool in_picture);

	// Moving the cameras along their paths.
	namespace path
	{
		// Puts the camera on its path if it moves there now, and returns true then.
		bool Step(PlacedCamera& camera, bool selected_now, bool controlled, double passed);
		// The camera where it would be if it was selected, for paths with the time of a demo.
		PlacedCamera Now(const PlacedCamera& camera);
		bool Moves(const PlacedCamera& camera);
		bool Ended(const PlacedCamera& camera);
		// The path of the selected camera if its points are drawn, in the player's view or in one of a camera.
		const Path* Drawn(bool in_picture);
		// Without moving the camera. The other one also stops a camera that moves along its path.
		void SelectPoint(size_t number);
		void MovePoint(size_t number, const Vec3& origin);
		std::string PointText(const Path& path, size_t number); // When the camera is there.
		// The line in the level and the cones of the cameras, for the player's view.
		void Draw();
		// The same for the camera's view, if the player wants that. A video never has it.
		void DrawInPicture(bool video);

		void BXT_CALL AddCommand(bxt_plugin*, int argc, const char* const* argv, void*);
		void BXT_CALL SetCommand(bxt_plugin*, int argc, const char* const* argv, void*);
		void BXT_CALL TimeCommand(bxt_plugin*, int argc, const char* const* argv, void*);
		void BXT_CALL GoCommand(bxt_plugin*, int argc, const char* const* argv, void*);
		void BXT_CALL RemoveCommand(bxt_plugin*, int argc, const char* const* argv, void*);
		void BXT_CALL ClearCommand(bxt_plugin*, int, const char* const*, void*);
		void BXT_CALL PlayCommand(bxt_plugin*, int, const char* const*, void*);
		void BXT_CALL StopCommand(bxt_plugin*, int, const char* const*, void*);
		std::vector<Command> Commands();
	}

	namespace effects
	{
		using AddEntity = int (*)(cl_entity_t*);
		using PlaySound = void (*)(TEMPENTITY*, float);

		extern void (__cdecl* original)(double, double, double, TEMPENTITY**, TEMPENTITY**, AddEntity, PlaySound);
		void __cdecl HUD_TempEntUpdate(double frame_time, double client_time, double gravity, TEMPENTITY** free_list,
			TEMPENTITY** active_list, AddEntity add_entity, PlaySound play_sound);
	}

	// A temporary camera that the player flies. The selected one stays the same in the meantime.
	namespace freecam
	{
		extern std::optional<PlacedCamera> camera;
		// Otherwise it can still go back to the player's view.
		bool Flies();
		// The view goes back to what it was before.
		void Stop();
		// The same, but at once and without telling the player.
		void Remove();
		// Instead of moving the selected camera.
		void Move(double passed);
		// After every frame.
		void CheckReturn();
		void BXT_CALL Command(bxt_plugin*, int, const char* const*, void*);
	}

	namespace control
	{
		// The player's keys and mouse move the camera.
		extern bool enabled;
		// Tells the player that they aren't flying anymore, if they were.
		void Stop();
		// In every frame, for demos.
		void Demo();
		void Reset();
		// The camera that the mouse turns around what it follows, or nullptr.
		PlacedCamera* Orbiting();
		// While the player holds a key in the menu, the mouse turns the selected camera and not the pointer. Returns why that's
		// not possible, or an empty text.
		std::string StartTurning();
		void StopTurning();
		bool Turning();
		bool Held(); // The same, but maybe the menu was closed in the meantime.

		extern void (__cdecl* original)(float, usercmd_t*, int);
		void __cdecl CL_CreateMove(float frame_time, usercmd_t* cmd, int active);

		// Who turns the camera in demos.
		enum class Mouse { UNKNOWN, GAME, OWN };
		extern Mouse mouse;
		extern bool mouse_started;
		// False while the player may use the console or the menu.
		extern bool in_game;
		// Whether the engine asks for the player's keys in demos, and if that turned the camera in this frame.
		extern bool engine_asks, turned_by_engine;
		extern std::map<int, std::string> held; // The keys and their commands.
	}

	void BXT_CALL PlaceCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL AddCommand(bxt_plugin*, int argc, const char* const* argv, void*);
	void BXT_CALL NextCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL PreviousCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL SelectCommand(bxt_plugin*, int argc, const char* const* argv, void*);
	void BXT_CALL RenameCommand(bxt_plugin*, int argc, const char* const* argv, void*);
	void BXT_CALL RemoveCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL LockCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL UndoCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL RedoCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL ZoomInCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL ZoomOutCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL ControlCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL OrbitCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL SwitchCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL GridCommand(bxt_plugin*, int, const char* const*, void*);
	void BXT_CALL FollowCommand(bxt_plugin*, int argc, const char* const* argv, void*);

	std::vector<Command> CameraCommands();
	std::vector<Command> SaveCommands();
	std::vector<Command> UndoCommands();
	std::vector<Function> ViewFunctions();
}
