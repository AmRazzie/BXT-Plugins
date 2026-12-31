// Clicking cameras and points of the campath in the level, and dragging points.

#include "scene.hpp"

#include <algorithm>
#include <cmath>

#include "game_menu.hpp"
#include "usage.hpp"

namespace camera
{
	namespace click
	{
		namespace
		{
			struct Spot
			{
				float x, y;
			};

			struct Hit
			{
				enum class What { NOTHING, POINT, CAMERA } what = What::NOTHING;
				int number = 0; // Of the point from 0, or the ID of the camera.
				std::string text;
				Area area;
			};

			struct Held
			{
				bool on = false, moved = false;
				int camera = 0;
				size_t point = 0;
				float from_x = 0, from_y = 0; // Where the player clicked.
				float beside_x = 0, beside_y = 0; // From the pointer to the point.
				float depth = 0; // How far in front of the view the point is.
			} held;

			Vec3 Along(const Vec3& from, const float* way, float distance)
			{
				return { from.x + way[0] * distance, from.y + way[1] * distance, from.z + way[2] * distance };
			}

			float Distance(const Vec3& a, const Vec3& b)
			{
				return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
			}

			struct Directions
			{
				explicit Directions(const LabelView& from)
				{
					const float angles[] = { from.view.angles.x, from.view.angles.y, from.view.angles.z };
					AngleVectors(angles, forward, right, up);
				}

				float forward[3], right[3], up[3];
			};

			// Cameras and points can be a bit inside of a wall.
			bool Sees(const Vec3& eye, const Vec3& to)
			{
				constexpr float INSIDE = 8;
				return (1 - game->Trace(eye, to)) * Distance(eye, to) <= INSIDE;
			}

			bool InTriangle(const Spot& at, const Spot& a, const Spot& b, const Spot& c)
			{
				const auto side = [&](const Spot& from, const Spot& to) { return (to.x - from.x) * (at.y - from.y) - (to.y - from.y) * (at.x - from.x); };
				const float first = side(a, b), second = side(b, c), third = side(c, a);
				return (first >= 0 && second >= 0 && third >= 0) || (first <= 0 && second <= 0 && third <= 0);
			}

			// Whether this place on the screen is on the cone of the camera.
			bool OnCone(const LabelView& from, const PathPoint& camera, const Spot& at)
			{
				Spot tip, ends[4];
				if (!PlaceInView(from, camera.place.origin, tip.x, tip.y))
					return false;
				const auto corners = ConeCorners(camera, CONE_LENGTH);
				for (int i = 0; i < 4; ++i)
					if (!PlaceInView(from, corners[i], ends[i].x, ends[i].y))
						return false;
				for (int i = 0; i < 4; ++i)
					if (InTriangle(at, tip, ends[i], ends[(i + 1) % 4]))
						return true;
				return InTriangle(at, ends[0], ends[1], ends[2]) || InTriangle(at, ends[0], ends[2], ends[3]);
			}

			Hit Find(float x, float y)
			{
				constexpr float NEAREST = 16; // Closer ones are where the player looks from.
				Hit hit;
				// The grid has no lines.
				const auto from = view->HasGrid() ? nullptr : ViewAt(x, y);
				if (!from)
					return hit;
				const bool in_picture = !IsPlayerView(*from);
				// Nor does a view that is in a video, except for the picture in the corner, which is a copy.
				if (in_picture ? recording->Active() && !recording->HasCamera() : recording->HasMain())
					return hit;
				bxt_screen screen;
				api->screen(plugin, &screen);
				const auto& eye = from->view.origin;
				const float reach = std::max(screen.height * 0.02f, 12.0f);
				const auto frame = [&](const Spot& at) {
					const int half = static_cast<int>(reach);
					return Area{ static_cast<int>(at.x) - half, static_cast<int>(at.y) - half, 2 * half, 2 * half };
				};

				// Points are small and can be at a camera, so they come first.
				float best = reach;
				if (const auto path = path::Drawn(in_picture))
					for (size_t i = 0; i < path->points.size(); ++i) {
						const auto& origin = path->points[i].place.origin;
						Spot at;
						if (Distance(eye, origin) < NEAREST || !PlaceInView(*from, origin, at.x, at.y))
							continue;
						const float away = std::hypot(at.x - x, at.y - y);
						if (away > best || !Sees(eye, origin))
							continue;
						best = away;
						hit = { Hit::What::POINT, static_cast<int>(i), "Point " + std::to_string(i + 1), frame(at) };
					}
				if (hit.what != Hit::What::NOTHING)
					return hit;

				// What's right below the pointer comes before a cone, which can be big on the screen.
				float nearest = 0;
				bool on_camera = false;
				for (const auto& drawn : DrawnCameras(in_picture)) {
					// It could only be in the way of others.
					if (drawn.selected)
						continue;
					const auto& origin = drawn.at.place.origin;
					const float distance = Distance(eye, origin);
					Spot at;
					if (distance < NEAREST || !PlaceInView(*from, origin, at.x, at.y))
						continue;
					const float away = std::hypot(at.x - x, at.y - y);
					const bool on = away <= reach;
					if (!on && !OnCone(*from, drawn.at, { x, y }))
						continue;
					const float order = on ? away : distance;
					const bool better = hit.what == Hit::What::NOTHING || (on != on_camera ? on : order < nearest);
					if (!better || !Sees(eye, origin))
						continue;
					nearest = order;
					on_camera = on;
					hit = { Hit::What::CAMERA, drawn.id, "Camera \"" + drawn.name + "\"", frame(at) };
				}
				return hit;
			}

			// The path that has the held point, or nullptr if it's gone in the meantime.
			const Path* HeldPath()
			{
				const auto placed = Selected();
				return held.on && placed && placed->id == held.camera && held.point < placed->path.points.size() ? &placed->path : nullptr;
			}

			// The point in the level that is at this place on the screen and as far in front of the view as the held one.
			bool Under(const LabelView& from, float x, float y, Vec3& out)
			{
				const Directions to(from);
				const auto middle = Along(from.view.origin, to.forward, held.depth);
				const float size = held.depth / 4;
				Spot zero, right, up;
				if (!PlaceInView(from, middle, zero.x, zero.y) || !PlaceInView(from, Along(middle, to.right, size), right.x, right.y)
					|| !PlaceInView(from, Along(middle, to.up, size), up.x, up.y))
					return false;
				const float a = right.x - zero.x, b = up.x - zero.x, c = right.y - zero.y, d = up.y - zero.y, all = a * d - b * c;
				if (std::abs(all) < 0.0001f)
					return false;
				const float way_x = x - zero.x, way_y = y - zero.y;
				out = Along(Along(middle, to.right, size * (way_x * d - way_y * b) / all), to.up, size * (way_y * a - way_x * c) / all);
				return true;
			}

			void Move()
			{
				float x, y;
				PointerPlace(x, y);
				const auto from = ViewAt(x, y);
				Vec3 origin;
				if (from && Under(*from, x + held.beside_x, y + held.beside_y, origin))
					path::MovePoint(held.point, origin);
			}
		}

		void Press(float x, float y)
		{
			Release();
			const auto hit = Find(x, y);
			if (hit.what == Hit::What::NOTHING)
				return;
			if (hit.what == Hit::What::CAMERA) {
				const auto& all = cameras[Map()].All();
				const auto camera = std::find_if(all.begin(), all.end(), [&](const PlacedCamera& camera) { return camera.id == hit.number; });
				if (camera != all.end()) {
					usage::Other("Selecting a camera in the level");
					SelectCamera(static_cast<int>(camera - all.begin()));
				}
				return;
			}
			usage::Other("Selecting a point of the campath in the level");
			path::SelectPoint(hit.number);
			const auto from = ViewAt(x, y);
			const auto placed = Selected();
			if (!from || !placed)
				return;
			held = {};
			held.camera = placed->id;
			held.point = hit.number;
			held.from_x = x;
			held.from_y = y;
			const auto& origin = placed->path.points[held.point].place.origin;
			const auto& eye = from->view.origin;
			const Directions to(*from);
			held.depth = (origin.x - eye.x) * to.forward[0] + (origin.y - eye.y) * to.forward[1] + (origin.z - eye.z) * to.forward[2];
			float at_x, at_y;
			if (held.depth <= 0 || !PlaceInView(*from, origin, at_x, at_y))
				return;
			held.beside_x = at_x - x;
			held.beside_y = at_y - y;
			held.on = true;
		}

		bool Holds()
		{
			return held.on;
		}

		void Release()
		{
			held.on = false;
		}

		void Wheel(int direction)
		{
			constexpr float STEP = 1.1f, LEAST = 16, MOST = 8192;
			if (!HeldPath() || Selected()->locked)
				return;
			held.depth = std::min(std::max(direction > 0 ? held.depth * STEP : held.depth / STEP, LEAST), MOST);
			held.moved = true;
		}

		std::string Update()
		{
			if (!held.on)
				return "";
			if (!HeldPath() || !MenuHasMouse()) {
				Release();
				return "";
			}
			float x, y;
			PointerPlace(x, y);
			// A click alone doesn't move it.
			constexpr float LEAST = 4;
			if (!held.moved && std::hypot(x - held.from_x, y - held.from_y) < LEAST)
				return "";
			if (!held.moved && Selected()->locked) {
				Release();
				return "This camera is locked, so its points can't be moved.";
			}
			if (!held.moved)
				usage::Other("Moving a point of the campath in the level");
			held.moved = true;
			Move();
			return "";
		}

		void Draw(Canvas& canvas)
		{
			float x, y;
			if (const auto path = HeldPath()) {
				PointerPlace(x, y);
				const auto from = ViewAt(x, y);
				float at_x, at_y;
				if (!from || !PlaceInView(*from, path->points[held.point].place.origin, at_x, at_y))
					return;
				constexpr int HALF = 12;
				DrawNamedFrame(canvas, { static_cast<int>(at_x) - HALF, static_cast<int>(at_y) - HALF, 2 * HALF, 2 * HALF },
					"Point " + std::to_string(held.point + 1) + " (mouse wheel: closer or farther)");
				return;
			}
			if (!PointsBesideMenus(x, y))
				return;
			const auto hit = Find(x, y);
			if (hit.what != Hit::What::NOTHING)
				DrawNamedFrame(canvas, hit.area, hit.text);
		}
	}
}
