#pragma once

#include <bitset>
#include <climits>
#include <utility>
#include <string>
#include <vector>

struct cl_entity_s;
struct ref_params_s;

namespace camera
{
	struct Vec3
	{
		float x = 0, y = 0, z = 0;
	};

	// Same as in the engine.
	void AngleVectors(const float angles[3], float forward[3], float right[3], float up[3]);

	struct CameraView
	{
		Vec3 origin, angles;
		bool corner = true; // Show the picture in the corner. Without it, the view is only for videos.
		int x = 0, y = 0, width = 0, height = 0; // On the player's screen, from the top left corner.
		float fov = 90;
		bool player = true; // Show the player.
		bool far_entities = true;
		bool far_effects = true;
		int target = 0; // An entity that the server should always send, or 0.
	};

	// Draws a second view of the level in a part of the screen.
	//
	// The engine can draw many views in a frame: it calls V_CalcRefdef() again as long as nextView is set there. The
	// game uses that for the small window of HLTV spectators. While there's a camera, every frame has three views:
	// 1. The player's view, as usual.
	// 2. The camera's view, in its rectangle.
	// 3. The player's view again with nothing drawn, so that what comes after it (the HUD, sounds) is calculated
	//    from the player's position and not from the camera's.
	class Camera
	{
	public:
		// What it needs from the game. The tests have their own version of this.
		class Game
		{
		public:
			virtual ~Game() = default;

			virtual cl_entity_s* ViewModel() = 0;
			virtual cl_entity_s* LocalPlayer() = 0;
			virtual void AddVisibleEntity(int type, cl_entity_s* entity) = 0;
			// Whether the server runs in this game, so it's not a demo or another server.
			virtual bool LocalServer() = 0;
			// Finds what can be seen from the origin. player_set is the engine's buffer for the player, which has to stay
			// the same. Returns false if it's not possible.
			virtual bool VisibleSet(const Vec3& origin, unsigned char* player_set, std::vector<unsigned char>& out) = 0;

			virtual bool RecordingDemo() = 0;
			// How many entities the player will get at most with this set.
			virtual int CountVisible(unsigned char* player_set) = 0;

			// In OpenGL coordinates: x, y from the bottom, width, height.
			virtual void GetViewport(int viewport[4]) = 0;
			// Limits drawing to a rectangle. nullptr for no limit.
			virtual void SetScissor(const int* rectangle) = 0;
			virtual void ClearToBlack() = 0;

			// For videos. Then the camera's view is drawn over the whole window, and the game puts the player's view back.
			enum class Picture
			{
				CORNER, // Draw it in the corner, there is no video.
				KEEP, // The video doesn't need a picture yet, so the last one is still good.
				VIDEO,
			};
			// Called once in a frame, with the time since the last one.
			virtual Picture NextPicture(double seconds) { return Picture::CORNER; }
			// Saves the player's view. Returns false if it can't make the picture.
			virtual bool BeginVideoPicture(const int window[4]) { return false; }
			virtual void EndVideoPicture(const CameraView& view) {}
		};

		explicit Camera(Game& game);

		// nullptr removes the camera.
		void Set(const CameraView* view);
		// Splits the screen between these views, in their rectangles, instead of the picture in the corner. A video of the
		// camera is still made of the view from Set(). Empty for no grid.
		void SetGrid(const std::vector<CameraView>& cells) { grid = cells; }
		bool HasGrid() const { return !grid.empty(); }
		bool DrawingGrid() const { return pass == Pass::CAMERA && cell >= 0; }

		// Whether the next view will be the camera's one. Until it begins, Move() can still change where it is.
		bool IsCameraNext(const ref_params_s& params) const;
		void Move(const Vec3& origin, const Vec3& angles, float fov);
		void MoveCell(size_t number, const Vec3& origin, const Vec3& angles, float fov);
		// Called when the engine asks for the next view. Returns true if it's not the player's view, and then everything
		// is already filled in.
		bool BeginView(ref_params_s& params, bool third_person);
		// Called when the player's view is ready.
		void EndPlayerView(ref_params_s& params);
		// Called while the engine draws the player's view, if it still uses the same parameters. In a demo, the engine puts the
		// ones from the demo there after EndPlayerView(), which don't ask for another view.
		void KeepRequest(ref_params_s& params);
		// Called after the last thing that is drawn in the world.
		void EndTriangles();
		// Called when all views are drawn, and can be called more than once.
		void EndFrame();
		// The engine is done with all views, and the next one belongs to a new frame.
		void NewFrame() { first_view = true; }
		// Whether the engine ignored that the camera wanted a view after the player's one.
		bool WasIgnored() const { return last_frame.requested && !last_frame.camera_view; }
		// What happened in the last frame, for finding problems.
		std::string Status() const;

		// Where the picture is in the window, in OpenGL coordinates. Returns false if it's not shown.
		bool CornerRectangle(int rectangle[4]) const;
		// The same for any of the views.
		void Rectangle(const CameraView& of, int rectangle[4]) const;
		// The view that is drawn now, while DrawingCamera().
		const CameraView& Drawn() const { return cell >= 0 ? drawn_grid[cell] : drawn; }

		static constexpr int BORDER = 2;

		bool DrawingPlayer() const { return pass == Pass::PLAYER; }
		bool DrawingCamera() const { return pass == Pass::CAMERA; }
		// Whether the camera's view is drawn for a video, and not only in the corner.
		bool DrawingVideo() const { return DrawingCamera() && for_video; }
		// Called when the engine is about to use its field of view. The engine first uses it to skip what's outside of the
		// view and then again for drawing, so it stays changed until the camera's view is over.
		void SetFov(float& engine_fov);
		// Called when the engine gets the strength of the screen fade. Returns true if this view shouldn't have it.
		bool SkipFade();

		// The server sends the entities near the player. These add the ones near the camera to them.
		// Called for every entity in order, added tells if the player gets it anyway. If this returns a set, try again
		// with that one, and call AddedEntity() if the entity was added.
		unsigned char* CheckEntity(int index, bool added, unsigned char* player_set);
		// The same for entities that are only for a demo, if CheckEntity() didn't add it.
		unsigned char* CheckFarEntity(int index);
		void AddedEntity(int index, bool for_demo = false);
		// Puts everything in the level into the demos that are being recorded, also without a camera.
		void SetDemoEverything(bool enabled) { demo_everything = enabled; }
		bool SendsEverything();

		// Whether the client got this entity only for the camera or a demo. The player's view shouldn't have it, because walls
		// don't always hide it, for example behind the sky.
		bool IsOnlyForCamera(int type, const cl_entity_s* entity) const;
		void KeepForCamera(int type, cl_entity_s* entity);
		// Effects such as explosions exist only in the client, which removes them when the player can't see them. Keeping
		// one makes it stay for the camera. Returns false if it can't be drawn.
		bool WantsEffects() const { return active && view.far_effects; }
		bool KeepEffect(cl_entity_s* entity);
		// The entities of the last map don't exist anymore.
		void ForgetEntities();

	private:
		enum class Pass
		{
			PLAYER,
			CAMERA,
			RESTORE,
		};

		void BeginCamera(ref_params_s& params, bool third_person);
		void BeginCorner(ref_params_s& params);
		void BeginCell(ref_params_s& params, int number);
		void Look(ref_params_s& params, const CameraView& from);
		// Puts the player's view back after the view for a video.
		void EndVideo();
		void BeginRestore(ref_params_s& params);
		void RestoreFov();
		void SavePlayer(const ref_params_s& params);
		void BeginPacket(unsigned char* player_set);
		bool HasTarget() const
		{
			for (const auto& one : grid)
				if (one.target)
					return true;
			return view.target != 0;
		}

		static constexpr int MAX_ENTITIES = 4096;

		Game& game;
		bool active = false;
		CameraView view;

		Pass pass = Pass::PLAYER;
		bool requested = false; // The views after the player's one were asked for in this frame.
		bool fade_in_views = false; // The screen fade is drawn in every view, and not once after them.
		bool for_video = false; // This frame has a picture for the video.
		int window[4] = {};
		bool scissor = false;
		bool first_view = true;
		struct
		{
			int player_views, viewport[4];
			bool old_next_view, old_only_client, game_has_views, requested, replaced, camera_view, restored;
		} last_frame = {};
		CameraView drawn; // Doesn't change in the middle of a frame.
		std::vector<CameraView> grid, drawn_grid;
		int cell = -1; // Of the grid that is drawn now, or -1 for another view.
		float current_fov = 90; // Of the view that is drawn now.
		struct
		{
			float origin[3], angles[3], forward[3], right[3], up[3];
			int viewport[4];
		} player = {};
		cl_entity_s* viewmodel = nullptr;
		void* viewmodel_model = nullptr;
		float* changed_fov = nullptr;
		float player_fov = 0;

		int last_index = INT_MAX;
		int own_count = 0; // Near the player.
		int near_count = 0; // Near the player or the camera.
		int extra_count = 0, far_count = 0, new_count = 0;
		bool demo_everything = false, everything = false;
		bool has_set = false;
		std::vector<unsigned char> set;
		// Every part of the biggest level.
		std::vector<unsigned char> everywhere = std::vector<unsigned char>(32768 / 8, static_cast<unsigned char>(0xff));
		std::bitset<MAX_ENTITIES> extra, last_extra;
		std::vector<std::pair<int, cl_entity_s*>> kept;
	};
}
