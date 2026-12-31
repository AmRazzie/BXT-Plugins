#include <algorithm>
#include <cmath>

#include <hlsdk.hpp>

#include "camera.hpp"

namespace camera
{
	namespace
	{
		// The most entities the engine sends at once. It leaves out the rest.
		constexpr int MAX_PACKET_ENTITIES = 256;
		// Room for entities that weren't counted, for example hidden ones shown by a BXT variable.
		constexpr int PACKET_RESERVE = 32;
		constexpr int NEW_IN_PACKET = 16;
		constexpr int MIN_SIZE = 16;

		template<typename T, size_t N>
		void Copy(const T (&from)[N], T (&to)[N])
		{
			std::copy(from, from + N, to);
		}

		// The rectangle of the picture in the real window, which can have another size.
		void Corner(const CameraView& view, const int viewport[4], const int window[4], int out[4])
		{
			const double scale_x = static_cast<double>(window[2]) / viewport[2];
			const double scale_y = static_cast<double>(window[3]) / viewport[3];
			const int left = window[0] + static_cast<int>(std::lround(view.x * scale_x));
			const int right = window[0] + static_cast<int>(std::lround((view.x + view.width) * scale_x));
			const int top = window[1] + window[3] - static_cast<int>(std::lround(view.y * scale_y));
			const int bottom = window[1] + window[3] - static_cast<int>(std::lround((view.y + view.height) * scale_y));
			out[0] = left;
			out[1] = bottom;
			out[2] = right - left;
			out[3] = top - bottom;
		}
	}

	void AngleVectors(const float angles[3], float forward[3], float right[3], float up[3])
	{
		const double to_radians = 3.14159265358979323846 / 180;
		const double sp = std::sin(angles[0] * to_radians), cp = std::cos(angles[0] * to_radians);
		const double sy = std::sin(angles[1] * to_radians), cy = std::cos(angles[1] * to_radians);
		const double sr = std::sin(angles[2] * to_radians), cr = std::cos(angles[2] * to_radians);
		const double vectors[3][3] = {
			{ cp * cy, cp * sy, -sp },
			{ -sr * sp * cy + cr * sy, -sr * sp * sy - cr * cy, -sr * cp },
			{ cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp },
		};
		for (int i = 0; i < 3; ++i) {
			forward[i] = static_cast<float>(vectors[0][i]);
			right[i] = static_cast<float>(vectors[1][i]);
			up[i] = static_cast<float>(vectors[2][i]);
		}
	}

	Camera::Camera(Game& game)
		: game(game)
	{
	}

	void Camera::Set(const CameraView* new_view)
	{
		if (new_view && !active) {
			// Starts with the next packet.
			last_index = INT_MAX;
			has_set = false;
		}
		active = new_view != nullptr;
		if (new_view) {
			view = *new_view;
		} else {
			grid.clear();
			ForgetEntities();
		}
	}

	bool Camera::IsCameraNext(const ref_params_t& params) const
	{
		return requested && params.nextView && pass == Pass::PLAYER;
	}

	void Camera::Move(const Vec3& origin, const Vec3& angles, float fov)
	{
		for (const auto changed : { &view, &drawn }) {
			changed->origin = origin;
			changed->angles = angles;
			changed->fov = fov;
		}
	}

	void Camera::MoveCell(size_t number, const Vec3& origin, const Vec3& angles, float fov)
	{
		for (const auto list : { &grid, &drawn_grid })
			if (number < list->size()) {
				auto& changed = (*list)[number];
				changed.origin = origin;
				changed.angles = angles;
				changed.fov = fov;
			}
	}

	bool Camera::BeginView(ref_params_t& params, bool third_person)
	{
		if (!requested || !params.nextView) {
			EndFrame();
			// These can still be from the last frame, or from a demo that was recorded with the camera. The game sets them
			// itself if it wants other views.
			if (first_view) {
				last_frame = {};
				last_frame.old_next_view = params.nextView != 0;
				last_frame.old_only_client = params.onlyClientDraw != 0;
				params.nextView = 0;
				params.onlyClientDraw = 0;
			}
			first_view = false;
			++last_frame.player_views;
			return false;
		}

		if (pass == Pass::PLAYER) {
			BeginCamera(params, third_person);
		} else if (pass == Pass::CAMERA && cell + 1 < static_cast<int>(drawn_grid.size())) {
			EndVideo();
			BeginCell(params, cell + 1);
		} else {
			BeginRestore(params);
		}
		return true;
	}

	void Camera::SavePlayer(const ref_params_t& params)
	{
		Copy(params.vieworg, player.origin);
		Copy(params.viewangles, player.angles);
		Copy(params.forward, player.forward);
		Copy(params.right, player.right);
		Copy(params.up, player.up);
	}

	void Camera::KeepRequest(ref_params_t& params)
	{
		if (pass != Pass::PLAYER || !requested || params.nextView)
			return;
		SavePlayer(params);
		params.nextView = 1;
		last_frame.replaced = true;
	}

	void Camera::EndPlayerView(ref_params_t& params)
	{
		// The game already has another view when spectating with the small window.
		last_frame.game_has_views = params.nextView != 0;
		if (!active || params.nextView)
			return;

		SavePlayer(params);
		Copy(params.viewport, player.viewport);
		std::copy(player.viewport, player.viewport + 4, last_frame.viewport);
		if (player.viewport[2] <= 0 || player.viewport[3] <= 0)
			return;

		const auto picture = game.NextPicture(params.paused ? 0 : params.frametime);
		for_video = picture == Game::Picture::VIDEO;
		if (grid.empty() && (picture == Game::Picture::KEEP
			|| (!for_video && (!view.corner || view.width < MIN_SIZE || view.height < MIN_SIZE)))) {
			// These are only for this frame.
			kept.clear();
			return;
		}

		drawn = view;
		drawn_grid = grid;
		cell = -1;
		requested = last_frame.requested = true;
		fade_in_views = false;
		params.nextView = 1;
	}

	void Camera::BeginCamera(ref_params_t& params, bool third_person)
	{
		pass = Pass::CAMERA;
		last_frame.camera_view = true;


		// The viewport is still the player's one here.
		game.GetViewport(window);
		for_video = for_video && game.BeginVideoPicture(window);
		if (for_video) {
			Copy(player.viewport, params.viewport);
			game.SetScissor(window);
			game.ClearToBlack();
			scissor = true;
			Look(params, drawn);
		} else if (!drawn_grid.empty()) {
			BeginCell(params, 0);
		} else {
			Look(params, drawn);
			BeginCorner(params);
		}

		// The weapon is only for the player's view. The engine doesn't draw it without a model.
		viewmodel = game.ViewModel();
		if (viewmodel) {
			viewmodel_model = viewmodel->model;
			viewmodel->model = nullptr;
		}

		// The list of visible entities starts from the beginning in the next frame, so the player's view won't have these.
		for (const auto& entity : kept)
			game.AddVisibleEntity(entity.first, entity.second);
		kept.clear();
		if (drawn.player && !third_person) {
			const auto entity = game.LocalPlayer();
			if (entity && entity->model)
				game.AddVisibleEntity(ET_PLAYER, entity);
		}
	}

	void Camera::Look(ref_params_t& params, const CameraView& from)
	{
		params.vieworg[0] = from.origin.x;
		params.vieworg[1] = from.origin.y;
		params.vieworg[2] = from.origin.z;
		params.viewangles[0] = from.angles.x;
		params.viewangles[1] = from.angles.y;
		params.viewangles[2] = from.angles.z;
		AngleVectors(params.viewangles, params.forward, params.right, params.up);
		params.onlyClientDraw = 0;
		params.nextView = 1;
		current_fov = from.fov;
	}

	void Camera::BeginCell(ref_params_t& params, int number)
	{
		cell = number;
		const auto& from = drawn_grid[number];
		Look(params, from);
		params.viewport[0] = player.viewport[0] + from.x;
		params.viewport[1] = player.viewport[1] + from.y;
		params.viewport[2] = from.width;
		params.viewport[3] = from.height;
		// The first one covers the player's view with black, also between the cells.
		if (number == 0) {
			game.SetScissor(window);
			game.ClearToBlack();
		}
		int inside[4];
		Corner(from, player.viewport, window, inside);
		game.SetScissor(inside);
		scissor = true;
	}

	void Camera::EndVideo()
	{
		if (!for_video)
			return;
		game.SetScissor(nullptr);
		game.EndVideoPicture(drawn);
		for_video = false;
	}

	void Camera::BeginCorner(ref_params_t& params)
	{
		params.viewport[0] = player.viewport[0] + drawn.x;
		params.viewport[1] = player.viewport[1] + drawn.y;
		params.viewport[2] = drawn.width;
		params.viewport[3] = drawn.height;

		// Without this, clearing the screen for the second view would also clear the first one.
		int inside[4];
		Corner(drawn, player.viewport, window, inside);
		const int outside[] = { inside[0] - BORDER, inside[1] - BORDER, inside[2] + 2 * BORDER, inside[3] + 2 * BORDER };
		game.SetScissor(outside);
		game.ClearToBlack();
		game.SetScissor(inside);
		scissor = true;
	}

	std::string Camera::Status() const
	{
		const auto& frame = last_frame;
		const auto yes = [](bool value) { return value ? "yes" : "no"; };
		return std::string("Camera is on: ") + yes(active) + ", picture is on: " + yes(view.corner)
			+ ", size: " + std::to_string(view.width) + "x" + std::to_string(view.height)
			+ "\nPlayer's views: " + std::to_string(frame.player_views)
			+ ", their size: " + std::to_string(frame.viewport[2]) + "x" + std::to_string(frame.viewport[3])
			+ ", the game has its own views: " + yes(frame.game_has_views)
			+ "\nCamera's view asked for: " + yes(frame.requested) + ", drawn: " + yes(frame.camera_view) + ", finished: " + yes(frame.restored)
			+ ", replaced by the demo: " + yes(frame.replaced)
			+ "\nLeft over: " + yes(frame.old_next_view) + ", " + yes(frame.old_only_client);
	}

	bool Camera::CornerRectangle(int rectangle[4]) const
	{
		if (!active || !view.corner || view.width < MIN_SIZE || view.height < MIN_SIZE || window[2] <= 0)
			return false;
		Corner(view, player.viewport, window, rectangle);
		return true;
	}

	void Camera::Rectangle(const CameraView& of, int rectangle[4]) const
	{
		Corner(of, player.viewport, window, rectangle);
	}

	void Camera::SetFov(float& engine_fov)
	{
		if (pass != Pass::CAMERA)
			return;
		if (!changed_fov) {
			changed_fov = &engine_fov;
			player_fov = engine_fov;
		}
		engine_fov = current_fov;
	}

	void Camera::RestoreFov()
	{
		if (changed_fov)
			*changed_fov = player_fov;
		changed_fov = nullptr;
	}

	void Camera::BeginRestore(ref_params_t& params)
	{
		RestoreFov();
		pass = Pass::RESTORE;
		last_frame.restored = first_view = true;

		Copy(player.origin, params.vieworg);
		Copy(player.angles, params.viewangles);
		Copy(player.forward, params.forward);
		Copy(player.right, params.right);
		Copy(player.up, params.up);
		Copy(player.viewport, params.viewport);
		params.onlyClientDraw = 1;
		params.nextView = 0;

		EndVideo();

		// Nothing gets through this.
		const int nothing[] = { 0, 0, 0, 0 };
		game.SetScissor(nothing);
	}

	void Camera::EndTriangles()
	{
		// If the engine may still draw the screen fade in this view, wait until the HUD.
		if (pass == Pass::RESTORE && fade_in_views && scissor) {
			game.SetScissor(nullptr);
			scissor = false;
		}
	}

	void Camera::EndFrame()
	{
		RestoreFov();
		if (scissor)
			game.SetScissor(nullptr);
		scissor = false;
		if (viewmodel && !viewmodel->model)
			viewmodel->model = static_cast<model_t*>(viewmodel_model);
		viewmodel = nullptr;
		viewmodel_model = nullptr;
		pass = Pass::PLAYER;
		cell = -1;
		requested = false;
	}

	bool Camera::SkipFade()
	{
		if (pass != Pass::PLAYER)
			return fade_in_views;
		if (requested)
			fade_in_views = true;
		return false;
	}

	bool Camera::SendsEverything()
	{
		return demo_everything && game.RecordingDemo();
	}

	void Camera::BeginPacket(unsigned char* player_set)
	{
		last_extra = extra;
		extra.reset();
		extra_count = far_count = new_count = 0;
		everything = player_set && SendsEverything();
		has_set = active && view.far_entities && player_set && game.VisibleSet(view.origin, player_set, set);
		// Also what's near the cameras of the grid.
		std::vector<unsigned char> more;
		for (const auto& other : grid)
			if (has_set && game.VisibleSet(other.origin, player_set, more))
				for (size_t i = 0; i < set.size() && i < more.size(); ++i)
					set[i] |= more[i];
		own_count = has_set || everything || (active && HasTarget()) ? game.CountVisible(player_set) : 0;
		near_count = own_count;
		if (has_set && everything) {
			// What the camera shows is more important than the rest.
			auto both = set;
			for (size_t i = 0; i < both.size(); ++i)
				both[i] |= player_set[i];
			near_count = game.CountVisible(both.data());
		}
	}

	unsigned char* Camera::CheckEntity(int index, bool added, unsigned char* player_set)
	{
		if (index <= last_index)
			BeginPacket(player_set);
		last_index = index;

		const bool is_target = active && player_set && (index == view.target
			|| std::any_of(grid.begin(), grid.end(), [index](const CameraView& one) { return index == one.target; }));
		if (added || !(has_set || is_target) || index <= 0 || index >= MAX_ENTITIES)
			return nullptr;
		// The player's own entities must never be left out because of the camera.
		if (own_count + extra_count + PACKET_RESERVE >= MAX_PACKET_ENTITIES)
			return nullptr;
		return is_target ? everywhere.data() : set.data();
	}

	unsigned char* Camera::CheckFarEntity(int index)
	{
		if (!everything || index <= 0 || index >= MAX_ENTITIES)
			return nullptr;
		if (near_count + far_count + PACKET_RESERVE >= MAX_PACKET_ENTITIES)
			return nullptr;
		// An entity takes much more space the first time, and too many at once wouldn't fit into the packet.
		if (!last_extra[index] && new_count >= NEW_IN_PACKET)
			return nullptr;
		return everywhere.data();
	}

	void Camera::AddedEntity(int index, bool for_demo)
	{
		++(for_demo ? far_count : extra_count);
		if (for_demo && !last_extra[index])
			++new_count;
		extra.set(index);
	}

	bool Camera::IsOnlyForCamera(int type, const cl_entity_t* entity) const
	{
		return type != ET_TEMPENTITY && entity->index > 0 && entity->index < MAX_ENTITIES
			&& extra[entity->index] && game.LocalServer();
	}

	void Camera::KeepForCamera(int type, cl_entity_t* entity)
	{
		if (!active)
			return;
		const auto value = std::make_pair(type, entity);
		if (std::find(kept.begin(), kept.end(), value) == kept.end())
			kept.push_back(value);
	}

	bool Camera::KeepEffect(cl_entity_t* entity)
	{
		if (!WantsEffects() || !entity->model)
			return false;
		// The engine does this for the effects that it accepts.
		entity->curstate.angles = entity->angles;
		entity->latched.prevangles = entity->angles;
		KeepForCamera(ET_NORMAL, entity);
		return true;
	}

	void Camera::ForgetEntities()
	{
		kept.clear();
		extra.reset();
	}
}
