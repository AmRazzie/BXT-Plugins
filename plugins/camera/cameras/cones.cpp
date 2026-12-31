// The cameras in the level, and what they see.

#include "scene.hpp"

#include <cmath>

namespace camera
{
	namespace
	{
		constexpr float DEGREES = 57.29578f;

		void AddLine(std::vector<float>& lines, const Vec3& from, const Vec3& to)
		{
			lines.insert(lines.end(), { from.x, from.y, from.z, to.x, to.y, to.z });
		}

		constexpr int SIDES[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };

		// The directions of a camera, and half of its view's size at a distance of 1.
		struct View
		{
			explicit View(const PathPoint& camera)
			{
				bxt_screen screen;
				api->screen(plugin, &screen);
				const float aspect = screen.width > 0 ? static_cast<float>(screen.height) / screen.width : 0.75f;
				const float angles[] = { camera.place.angles.x, camera.place.angles.y, camera.place.angles.z };
				AngleVectors(angles, forward, right, up);
				wide = std::tan(std::min(std::max(camera.fov, 1.0f), 170.0f) / 2 / DEGREES);
				high = wide * aspect;
			}

			// With a length of 1.
			Vec3 Direction(float side, float above) const
			{
				const float length = std::sqrt(1 + side * side + above * above);
				return { (forward[0] + right[0] * side + up[0] * above) / length, (forward[1] + right[1] * side + up[1] * above) / length,
					(forward[2] + right[2] * side + up[2] * above) / length };
			}

			float forward[3], right[3], up[3], wide, high;
		};
	}

	std::array<Vec3, 4> ConeCorners(const PathPoint& camera, float length)
	{
		const View view(camera);
		// The length is the one of the edges, so that a wide view isn't much bigger than others.
		const float away = length / std::sqrt(1 + view.wide * view.wide + view.high * view.high);
		std::array<Vec3, 4> corners;
		for (int i = 0; i < 4; ++i) {
			const float side = SIDES[i][0] * view.wide * away, above = SIDES[i][1] * view.high * away;
			const auto& origin = camera.place.origin;
			corners[i] = { origin.x + view.forward[0] * away + view.right[0] * side + view.up[0] * above,
				origin.y + view.forward[1] * away + view.right[1] * side + view.up[1] * above,
				origin.z + view.forward[2] * away + view.right[2] * side + view.up[2] * above };
		}
		return corners;
	}

	void AddCone(std::vector<float>& lines, const PathPoint& camera, float length)
	{
		const View view(camera);
		const auto& forward = view.forward;
		const auto& right = view.right;
		const auto& up = view.up;
		const auto at = [&](float away, float side, float above) {
			const auto& origin = camera.place.origin;
			return Vec3{ origin.x + forward[0] * away + right[0] * side + up[0] * above, origin.y + forward[1] * away + right[1] * side + up[1] * above,
				origin.z + forward[2] * away + right[2] * side + up[2] * above };
		};
		const auto corners = ConeCorners(camera, length);
		const float away = length / std::sqrt(1 + view.wide * view.wide + view.high * view.high);
		// The camera itself is a box behind that.
		const float size = length / 16;
		const auto box = [&](int i, float back) { return at(-back, SIDES[i][0] * size, SIDES[i][1] * size); };
		for (int i = 0; i < 4; ++i) {
			const int next = (i + 1) % 4;
			AddLine(lines, camera.place.origin, corners[i]);
			AddLine(lines, corners[i], corners[next]);
			AddLine(lines, box(i, 0), box(next, 0));
			AddLine(lines, box(i, 4 * size), box(next, 4 * size));
			AddLine(lines, box(i, 0), box(i, 4 * size));
		}
		// A mark at the side that is up.
		const float mark = view.high * away;
		AddLine(lines, at(away, -mark / 4, mark), at(away, 0, mark * 1.3f));
		AddLine(lines, at(away, mark / 4, mark), at(away, 0, mark * 1.3f));
	}

	namespace
	{
		// Farther than any level.
		constexpr float FAR_AWAY = 16384;

		Vec3 WallAt(const Vec3& from, const Vec3& direction)
		{
			const auto at = [&](float distance) {
				return Vec3{ from.x + direction.x * distance, from.y + direction.y * distance, from.z + direction.z * distance };
			};
			// A little before the wall, or it would hide the line.
			constexpr float SPACE = 1;
			return at(std::max(game->Trace(from, at(FAR_AWAY)) * FAR_AWAY - SPACE, 0.0f));
		}
	}

	// The edges of what the camera sees, until the walls.
	static void AddView(std::vector<float>& lines, const PathPoint& camera)
	{
		constexpr int PARTS = 24; // Of every side.
		const View view(camera);
		const auto direction = [&](int side, int part) {
			const int next = (side + 1) % 4;
			const float moved = static_cast<float>(part) / PARTS;
			const float x = SIDES[side][0] + (SIDES[next][0] - SIDES[side][0]) * moved, y = SIDES[side][1] + (SIDES[next][1] - SIDES[side][1]) * moved;
			return view.Direction(x * view.wide, y * view.high);
		};
		const auto& origin = camera.place.origin;
		const auto first = WallAt(origin, direction(0, 0));
		auto last = first;
		for (int side = 0; side < 4; ++side) {
			AddLine(lines, origin, last);
			for (int part = 1; part <= PARTS; ++part) {
				const auto next = side == 3 && part == PARTS ? first : WallAt(origin, direction(side, part));
				AddLine(lines, last, next);
				last = next;
			}
		}
	}

	// From the middle of the camera to what it points at, with a small cross there.
	static void AddRay(std::vector<float>& lines, const PathPoint& camera)
	{
		constexpr float SIZE = 6;
		const View view(camera);
		const auto end = WallAt(camera.place.origin, view.Direction(0, 0));
		AddLine(lines, camera.place.origin, end);
		const auto& right = view.right;
		const auto& up = view.up;
		AddLine(lines, { end.x - right[0] * SIZE, end.y - right[1] * SIZE, end.z - right[2] * SIZE },
			{ end.x + right[0] * SIZE, end.y + right[1] * SIZE, end.z + right[2] * SIZE });
		AddLine(lines, { end.x - up[0] * SIZE, end.y - up[1] * SIZE, end.z - up[2] * SIZE }, { end.x + up[0] * SIZE, end.y + up[1] * SIZE, end.z + up[2] * SIZE });
	}

	std::vector<DrawnCamera> DrawnCameras(bool in_picture)
	{
		std::vector<DrawnCamera> all;
		const int wanted = static_cast<int>(Number(cvars.cones, 0, 2)); // None, the selected one or all.
		if (wanted == 0 || NoHud())
			return all;
		const auto current = Selected();
		if (current && !(in_picture && !freecam::camera)) {
			// It can be on its way from another one.
			const bool moves = shown && !freecam::camera;
			all.push_back({ current->id, current->name, moves ? PathPoint{ shown->place, shown->fov } : PathPoint{ current->place, current->Fov() }, true });
		}
		if (wanted == 2)
			for (const auto& camera : cameras[Map()].All()) {
				// One that moves behind something is only there while it's selected.
				if ((current && camera.id == current->id) || camera.away || camera.follow.mode == Follow::Mode::BEHIND)
					continue;
				const auto now = path::Now(camera);
				all.push_back({ camera.id, camera.name, { now.place, now.Fov() }, false });
			}
		return all;
	}

	std::vector<LevelLines> CameraCones(bool in_picture)
	{
		std::vector<float> selected, others;
		for (const auto& drawn : DrawnCameras(in_picture)) {
			auto& lines = drawn.selected ? selected : others;
			AddCone(lines, drawn.at, CONE_LENGTH);
			if (Enabled(cvars.cones_long))
				AddView(lines, drawn.at);
			if (Enabled(cvars.ray))
				AddRay(lines, drawn.at);
		}
		std::vector<LevelLines> all;
		if (!others.empty())
			all.push_back({ others, { 0.35f, 0.75f, 1, 1 }, 1 });
		if (!selected.empty())
			all.push_back({ selected, { 1, 0.69f, 0.1f, 1 }, 2 });
		return all;
	}
}
