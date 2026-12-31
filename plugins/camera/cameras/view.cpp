// Drawing the camera's view in the game.

#include "scene.hpp"

#include <cmath>

#include "demo.hpp"
#include "game_menu.hpp"
#include "menu.hpp"
#include "times.hpp"

namespace camera
{
	Place player_view;
	Vec3 player_head;
	float player_feet = 0;
	bool player_in_water = false;
	PlayerGround player_ground;
	ref_params_t* engine_params;
	double view_seconds = 0;
	std::optional<Glide::View> shown;
	std::set<int> visible, last_visible;
	bool whole_screen = false;
	double selected_at = -100;
	double orbit_at = -100;

	namespace
	{
		constexpr double NAME_SECONDS = 2;

		// These are what the functions below call next.
		void (__cdecl* next_V_CalcRefdef)(ref_params_t*);
		int (__cdecl* next_CL_IsThirdPerson)();
		void (__cdecl* next_HUD_DrawTransparentTriangles)();
		int (__cdecl* next_HUD_AddEntity)(int, cl_entity_t*, char*);
		int (__cdecl* next_V_FadeAlpha)();
		void (__cdecl* next_R_DrawViewModel)();
		void (__cdecl* next_R_PreDrawViewModel)();
		void (__cdecl* next_R_DrawParticles)();
		void (__cdecl* next_R_SetFrustum)();
		int (__cdecl* next_AddToFullPack)(entity_state_t*, int, edict_t*, edict_t*, int, int, unsigned char*);

		bool ThirdPerson()
		{
			return next_CL_IsThirdPerson && HasFunction("client:CL_IsThirdPerson") && next_CL_IsThirdPerson();
		}

		int __cdecl CL_IsThirdPerson()
		{
			return next_CL_IsThirdPerson();
		}

		void SetPlayerView(const ref_params_t& params)
		{
			player_view = {
				{ params.vieworg[0], params.vieworg[1], params.vieworg[2] },
				{ params.viewangles[0], params.viewangles[1], params.viewangles[2] },
			};
			player_head = player_view.origin;
			if (ThirdPerson())
				player_head = { params.simorg[0] + params.viewheight[0], params.simorg[1] + params.viewheight[1],
					params.simorg[2] + params.viewheight[2] };
			// The middle of the player is lower while ducking. The view is at exactly this height only then.
			const bool ducks = std::abs(params.viewheight[2] - 12) < 0.1f;
			player_feet = params.simorg[2] - (ducks ? 18 : 36);
			player_ground.Set(params.onground);
			player_in_water = params.waterlevel >= 2;
		}

		void FindEngineParams(ref_params_t* params)
		{
			size_t size = 0;
			const auto base = reinterpret_cast<uintptr_t>(api->module(plugin, "engine", &size));
			const auto address = reinterpret_cast<uintptr_t>(params);
			engine_params = base && address >= base && address < base + size ? params : nullptr;
		}

		// For the first view of a frame in a demo, the engine calls V_CalcRefdef(), and then replaces everything in the parameters
		// with what's in the demo, also nextView. It looks at nextView again only when this view is drawn, so the camera's view has to
		// be asked for in between.
		namespace player_params
		{
			ref_params_t* current = nullptr; // Until the engine is done with the player's view.
			constexpr int ENOUGH_FRAMES = 10;
			int ignored = 0;

			// Only for functions that the engine calls while it draws a view. The parameters can be on the stack of the function that
			// draws all views.
			void KeepRequest()
			{
				uintptr_t here = 0;
				if (!current || (current != engine_params && reinterpret_cast<uintptr_t>(current) < reinterpret_cast<uintptr_t>(&here)))
					return;
				view->KeepRequest(*current);
				SetPlayerView(*current);
				current = nullptr;
			}

			// Between two frames.
			void Check()
			{
				if (!game->PlayingDemo() || !view->WasIgnored())
					ignored = 0;
				else if (++ignored == ENOUGH_FRAMES)
					Print("This game doesn't draw the camera while a demo plays. bxt_camera_status shows more about it.");
			}
		}

		void __cdecl V_CalcRefdef(ref_params_t* params)
		{
			player_params::current = nullptr;
			if (view->IsCameraNext(*params))
				MoveCamera();
			if (view->BeginView(*params, ThirdPerson()))
				return;
			ForgetLabelViews();

			next_V_CalcRefdef(params);
			if (!params->paused)
				view_seconds += params->frametime;
			SetPlayerView(*params);

			if (!engine_params)
				FindEngineParams(params);
			// Asks the engine for the view of the camera after this one.
			view->EndPlayerView(*params);
			player_params::current = params;
		}

		void __cdecl HUD_DrawTransparentTriangles()
		{
			if (view->DrawingPlayer()) {
				next_HUD_DrawTransparentTriangles();
				return;
			}
			// Without what Bunnymod XT and other plugins draw.
			if (view->DrawingCamera()) {
				// What other plugins draw into the level. A video has it only with the HUD.
				if (view->DrawingVideo() ? recording->HasCameraHud() : Enabled(cvars.drawings))
					next_HUD_DrawTransparentTriangles();
				else
					CallGame("client:HUD_DrawTransparentTriangles");
				if (!view->DrawingGrid()) {
					KeepProjection();
					if (!recording->Active() || recording->HasCamera())
						path::DrawInPicture(view->DrawingVideo());
				}
				if (!view->DrawingVideo())
					KeepLabelView();
			}
			view->EndTriangles();
		}

		// Entities that are only there for the camera stay out of the player's view.
		int __cdecl HUD_AddEntity(int type, cl_entity_t* entity, char* model_name)
		{
			const int added = next_HUD_AddEntity(type, entity, model_name);
			if (added && type != ET_TEMPENTITY && entity->index > 0)
				visible.insert(entity->index);
			if (!view->IsOnlyForCamera(type, entity))
				return added;
			if (added)
				view->KeepForCamera(type, entity);
			return 0;
		}

		int __cdecl V_FadeAlpha()
		{
			return view->SkipFade() ? 0 : next_V_FadeAlpha();
		}

		void __cdecl R_DrawViewModel()
		{
			if (view->DrawingPlayer())
				next_R_DrawViewModel();
		}

		void __cdecl R_PreDrawViewModel()
		{
			if (view->DrawingPlayer())
				next_R_PreDrawViewModel();
		}

		void __cdecl R_DrawParticles()
		{
			player_params::KeepRequest();
			if (view->DrawingPlayer() || view->DrawingCamera())
				next_R_DrawParticles();
		}

		void __cdecl R_SetFrustum()
		{
			player_params::KeepRequest();
			if (view->DrawingPlayer()) {
				next_R_SetFrustum();
				return;
			}
			if (const auto fov = static_cast<float*>(api->get_interface(plugin, "engine:scr_fov_value")))
				view->SetFov(*fov);
			// Bunnymod XT would use the field of view from its own settings.
			CallGame("engine:R_SetFrustum");
		}

		int __cdecl AddToFullPack(entity_state_t* state, int index, edict_t* entity, edict_t* host, int host_flags,
			int is_player, unsigned char* set)
		{
			int added = next_AddToFullPack(state, index, entity, host, host_flags, is_player, set);
			if (host != game->PlayerEdict())
				return added;
			if (const auto camera_set = view->CheckEntity(index, added != 0, set)) {
				added = next_AddToFullPack(state, index, entity, host, host_flags, is_player, camera_set);
				if (added)
					view->AddedEntity(index);
			}
			if (!added) {
				if (const auto everywhere = view->CheckFarEntity(index)) {
					added = next_AddToFullPack(state, index, entity, host, host_flags, is_player, everywhere);
					if (added)
						view->AddedEntity(index, true);
				}
			}
			return added;
		}
	}

	void EndViews()
	{
		player_params::current = nullptr;
		view->EndFrame();
		view->NewFrame();
		if (!visible.empty())
			last_visible = std::move(visible);
		visible.clear();
		// A demo that is recorded gets this with every packet, and would play without the player's view.
		if (engine_params)
			engine_params->onlyClientDraw = 0;
	}

	void CheckViews()
	{
		player_params::Check();
	}

	void ForgetView()
	{
		player_params::current = nullptr;
	}

	namespace effects
	{
		void (__cdecl* original)(double, double, double, TEMPENTITY**, TEMPENTITY**, AddEntity, PlaySound);
		namespace
		{
			AddEntity engine_add_entity;

			// The game removes effects when the engine doesn't accept them for the player's view.
			int AddOrKeep(cl_entity_t* entity)
			{
				const int added = engine_add_entity(entity);
				return added ? added : view->KeepEffect(entity);
			}
		}

		void __cdecl HUD_TempEntUpdate(double frame_time, double client_time, double gravity, TEMPENTITY** free_list,
			TEMPENTITY** active_list, AddEntity add_entity, PlaySound play_sound)
		{
			if (view->WantsEffects()) {
				engine_add_entity = add_entity;
				add_entity = AddOrKeep;
			}
			original(frame_time, client_time, gravity, free_list, active_list, add_entity, play_sound);
		}
	}

	namespace
	{
		constexpr size_t MOST_CELLS = 4;
		struct CellName
		{
			std::string name;
			Area area;
			bool selected;
			int id;
		};
		std::vector<CellName> cell_names;

		// Two are next to each other in the middle, and more are in two rows, so they keep the shape of the screen.
		void PlaceCell(CameraView& cell, const bxt_screen& screen, size_t number, size_t count)
		{
			constexpr int columns = 2, gap = 1;
			const int width = screen.width / columns, height = screen.height / columns;
			const int top = count == 2 ? (screen.height - height) / 2 : 0;
			cell.x = static_cast<int>(number) % columns * width + gap;
			cell.y = top + static_cast<int>(number) / columns * height + gap;
			cell.width = width - 2 * gap;
			cell.height = height - 2 * gap;
		}
	}

	std::vector<PlacedCamera*> GridCameras()
	{
		std::vector<PlacedCamera*> in_grid;
		if (!Enabled(cvars.grid) || !Enabled(cvars.show) || freecam::camera || !Selected())
			return in_grid;
		auto& list = cameras[Map()];
		for (size_t i = 0; i < list.All().size() && in_grid.size() < MOST_CELLS; ++i) {
			auto& camera = list.At(i);
			if (camera.settings.in_grid != 0 && (!camera.away || camera.Travels()))
				in_grid.push_back(&camera);
		}
		// It would cover the whole screen, and the player would only see that camera.
		// And while the player controls a camera, they have to see it.
		const bool sees_controlled = !control::enabled || std::find(in_grid.begin(), in_grid.end(), Selected()) != in_grid.end();
		if (in_grid.size() < 2 || !sees_controlled)
			in_grid.clear();
		return in_grid;
	}

	void DrawGridNames()
	{
		constexpr float SELECTED[] = { 1, 0.7f, 0.1f };
		// In the middle, because cl_showfps is in a corner of the first one.
		if (view->HasGrid())
			for (const auto& cell : cell_names)
				api->draw_text(plugin, cell.area.x + std::max((cell.area.width - TextWidth(cell.name)) / 2, 5), cell.area.y + 5, cell.name.c_str(), cell.selected ? SELECTED : nullptr);
	}

	PlacedCamera* GridCameraAt(float x, float y)
	{
		if (!view->HasGrid())
			return nullptr;
		const auto cell = std::find_if(cell_names.begin(), cell_names.end(), [&](const CellName& cell) { return cell.area.Has(x, y); });
		if (cell == cell_names.end())
			return nullptr;
		// It may have been removed since then.
		auto& list = cameras[Map()];
		for (size_t i = 0; i < list.All().size(); ++i)
			if (list.At(i).id == cell->id)
				return &list.At(i);
		return nullptr;
	}

	void DrawGridPointed()
	{
		constexpr int WIDTH = 2;
		constexpr Color COLOR{ 1, 0.7f, 0.1f };
		float x, y;
		const auto camera = PointsBesideMenus(x, y) ? GridCameraAt(x, y) : nullptr;
		if (!camera)
			return;
		for (const auto& cell : cell_names) {
			if (cell.id != camera->id)
				continue;
			const auto& area = cell.area;
			FillRectangle({ area.x, area.y, area.width, WIDTH }, COLOR);
			FillRectangle({ area.x, area.y + area.height - WIDTH, area.width, WIDTH }, COLOR);
			FillRectangle({ area.x, area.y + WIDTH, WIDTH, area.height - 2 * WIDTH }, COLOR);
			FillRectangle({ area.x + area.width - WIDTH, area.y + WIDTH, WIDTH, area.height - 2 * WIDTH }, COLOR);
		}
	}

	CameraView DrawView(const bxt_screen& screen, std::vector<std::string>& info)
	{
		UpdateSettings();
		freecam::CheckReturn();
		const bool show = Enabled(cvars.show) || freecam::camera;
		const auto placed = show || recording->Active() ? ViewedCamera() : nullptr;
		if ((!show || !placed) && !demo::Moving())
			control::Stop();
		if (!placed) {
			view->Set(nullptr);
			view_seconds = 0;
			shown.reset();
			glide.Stop();
			if (recording->Active())
				info.push_back("Recording waits, there's no camera on this map");
			return {};
		}

		CameraView settings;
		// A view on the whole screen isn't a part of the HUD.
		settings.corner = show && (whole_screen || !PluginHidden());
		// MoveCamera() changes these before they are drawn, but the server already needs to know what's near the camera.
		if (!shown)
			shown = Glide::View{ placed->place, placed->Fov() };
		settings.target = placed->Entity();
		settings.origin = shown->place.origin;
		settings.angles = shown->place.angles;

		// The grid takes the place of the whole screen. After it, the player sees the game again.
		const auto in_grid = GridCameras();
		if (!in_grid.empty())
			whole_screen = false;

		const float scale = Number(cvars.size, 0.05f, 1);
		settings.width = static_cast<int>(screen.width * scale);
		settings.height = static_cast<int>(screen.height * scale);
		// A big picture has no room for the margin.
		settings.x = std::min(MARGIN, screen.width - settings.width);
		settings.y = std::min(MARGIN, screen.height - settings.height);
		const auto corner = LowerText(cvars.position);
		if (corner.find("right") != std::string::npos)
			settings.x = screen.width - settings.width - settings.x;
		if (corner.find("bottom") != std::string::npos)
			settings.y = screen.height - settings.height - settings.y;

		if (whole_screen) {
			settings.x = settings.y = 0;
			settings.width = screen.width;
			settings.height = screen.height;
		}

		settings.fov = shown->fov;
		settings.player = Enabled(cvars.player);
		settings.far_entities = Enabled(cvars.far_entities);
		settings.far_effects = Enabled(cvars.far_effects);
		if (!in_grid.empty())
			settings.corner = false;
		view->Set(&settings);

		std::vector<CameraView> cells;
		cell_names.clear();
		for (size_t i = 0; i < in_grid.size(); ++i) {
			const auto& camera = *in_grid[i];
			auto cell = settings;
			const auto from = ShownOf(camera);
			cell.origin = from.place.origin;
			cell.angles = from.place.angles;
			cell.fov = from.fov;
			cell.target = camera.Entity();
			PlaceCell(cell, screen, i, in_grid.size());
			cells.push_back(cell);
			cell_names.push_back({ camera.name, { cell.x, cell.y, cell.width, cell.height }, &camera == Selected(), camera.id });
		}
		view->SetGrid(cells);
		const bool in_corner = settings.corner;

		std::vector<std::string> lines;
		const auto write = [&](const std::string& line) { lines.push_back(line); };
		if (control::enabled)
			write(freecam::camera ? "Freecam" : "Controlling the camera");
		else if (control::Orbiting() && Now() - orbit_at < NAME_SECONDS)
			write("Turning the camera with the mouse");
		if (recording->Active())
			write("Recording " + TimeText(recording->Seconds()));
		if (cells.empty() && !freecam::camera && Now() - selected_at < NAME_SECONDS && cameras[Map()].All().size() > 1)
			write("Camera: " + placed->name);
		if (!in_corner || settings.width > screen.width / 2) {
			info.insert(info.end(), lines.begin(), lines.end());
			return in_corner ? settings : CameraView{};
		}
		// At the edge of the picture that is further away from the edge of the screen, where cl_showfps and the health are.
		const int height = static_cast<int>(lines.size()) * screen.line_height;
		int y = settings.y + settings.height / 2 > screen.height / 2 ? settings.y + 5 : std::max(settings.y + settings.height - 5 - height, settings.y + 5);
		for (const auto& line : lines) {
			// A long name can be wider than a small picture, and still has to be on the screen.
			const int x = std::max(std::min(settings.x + 5, screen.width - MARGIN - TextWidth(line)), 0);
			api->draw_text(plugin, x, y, line.c_str(), nullptr);
			y += screen.line_height;
		}
		return in_corner ? settings : CameraView{};
	}

	std::vector<Function> ViewFunctions()
	{
		return {
			FUNCTION("client", V_CalcRefdef, "there is no picture"),
			FUNCTION("client", CL_IsThirdPerson, nullptr),
			FUNCTION("client", HUD_DrawTransparentTriangles, "the picture also has what other plugins draw"),
			FUNCTION("client", HUD_AddEntity, "you can see far entities through the sky"),
			FUNCTION("engine", V_FadeAlpha, "the picture has the screen fade"),
			FUNCTION("engine", R_DrawViewModel, "the picture can have your weapon"),
			FUNCTION("engine", R_PreDrawViewModel, nullptr),
			FUNCTION("engine", R_DrawParticles, nullptr),
			FUNCTION("engine", R_SetFrustum, "bxt_camera_fov doesn't work"),
			FUNCTION("server", AddToFullPack, "there are no far entities"),
		};
	}
}
