// A camera that is only there while the player flies it. It isn't in the list of the map, so it's never saved or switched to.

#include "scene.hpp"

#include "record.hpp"

namespace camera
{
	namespace freecam
	{
		std::optional<PlacedCamera> camera;

		namespace
		{
			// The view goes back to the player's own one now.
			bool returns = false;
			bool old_whole_screen = false;

			Glide::View PlayerView()
			{
				const auto fov = static_cast<const float*>(api->get_interface(plugin, "engine:scr_fov_value"));
				auto place = player_view;
				place.angles.z = 0;
				return { place, fov && *fov > 0 ? *fov : 90 };
			}
		}

		bool Flies()
		{
			return camera && !returns;
		}

		void Remove()
		{
			if (!camera)
				return;
			if (Flies())
				control::enabled = false;
			camera.reset();
			whole_screen = old_whole_screen;
			// The camera that is selected can have moved on in the meantime.
			follower_camera = 0;
			follower.Reset();
		}

		void Stop()
		{
			if (!Flies())
				return;
			control::enabled = false;
			Print("You control the player again.");
			const float seconds = std::max(Number(cvars.select_time, 0, 60), START_SECONDS);
			const auto from = shown;
			if (old_whole_screen && Selected() && Enabled(cvars.show)) {
				Remove();
			} else if (whole_screen && from) {
				returns = true;
			} else {
				Remove();
				return;
			}
			if (from)
				glide.Start(*from, seconds);
		}

		void Move(double passed)
		{
			// Demos can go on to another level.
			if (!SameName(camera->map, Map())) {
				camera->map = Map();
				camera->place = PlayerView().place;
				glide.Stop();
			}
			if (returns) {
				const auto view = PlayerView();
				camera->place = view.place;
				camera->fov = view.fov;
			}
			shown = glide.Step({ camera->place, camera->fov }, passed);
			view->Move(shown->place.origin, shown->place.angles, shown->fov);
		}

		void CheckReturn()
		{
			if (!returns || glide.Active())
				return;
			Remove();
			// The next picture is the one of the selected camera again.
			shown.reset();
		}

		void BXT_CALL Command(bxt_plugin*, int, const char* const*, void*)
		{
			if (Flies()) {
				Stop();
				return;
			}
			const auto map = LoadedMap();
			if (map.empty())
				return;
			if (!control::original) {
				Print("CL_CreateMove couldn't be hooked in this game, so there's no freecam.");
				return;
			}
			// It starts with what the player sees.
			const bool from_camera = shown && (camera || control::enabled || (whole_screen && Selected() && Enabled(cvars.show)));
			const auto start = from_camera ? *shown : PlayerView();
			control::Stop();
			if (!camera)
				old_whole_screen = whole_screen;
			returns = false;
			camera = PlacedCamera{ NewCameraId(), "Freecam", start.place, start.fov };
			camera->map = map;
			whole_screen = true;
			glide.Stop();
			shown = start;
			control::enabled = true;
			control::mouse = control::Mouse::UNKNOWN;
			Print("You fly a temporary camera. Move and look around like the player, jump goes up and duck goes down. "
				"Run bxt_camera_freecam again to stop, or bxt_camera_place to leave a camera where you are.");
			TellMissing();
		}
	}

	PlacedCamera* ViewedCamera()
	{
		return freecam::camera ? &*freecam::camera : Selected();
	}
}
