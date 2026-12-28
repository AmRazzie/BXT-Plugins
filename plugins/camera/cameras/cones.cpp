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
	}

	void AddCone(std::vector<float>& lines, const PathPoint& camera, float length)
	{
		bxt_screen screen;
		api->screen(plugin, &screen);
		const float aspect = screen.width > 0 ? static_cast<float>(screen.height) / screen.width : 0.75f;
		const float angles[] = { camera.place.angles.x, camera.place.angles.y, camera.place.angles.z };
		float forward[3], right[3], up[3];
		AngleVectors(angles, forward, right, up);
		const auto at = [&](float away, float side, float above) {
			const auto& origin = camera.place.origin;
			return Vec3{ origin.x + forward[0] * away + right[0] * side + up[0] * above, origin.y + forward[1] * away + right[1] * side + up[1] * above,
				origin.z + forward[2] * away + right[2] * side + up[2] * above };
		};
		const int sides[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };

		// The length is the one of the edges, so that a wide view isn't much bigger than others.
		const float wide = std::tan(std::min(std::max(camera.fov, 1.0f), 170.0f) / 2 / DEGREES), high = wide * aspect;
		const float away = length / std::sqrt(1 + wide * wide + high * high);
		const auto corner = [&](int i) { return at(away, sides[i][0] * wide * away, sides[i][1] * high * away); };
		// The camera itself is a box behind that.
		const float size = length / 16;
		const auto box = [&](int i, float back) { return at(-back, sides[i][0] * size, sides[i][1] * size); };
		for (int i = 0; i < 4; ++i) {
			const int next = (i + 1) % 4;
			AddLine(lines, camera.place.origin, corner(i));
			AddLine(lines, corner(i), corner(next));
			AddLine(lines, box(i, 0), box(next, 0));
			AddLine(lines, box(i, 4 * size), box(next, 4 * size));
			AddLine(lines, box(i, 0), box(i, 4 * size));
		}
		// A mark at the side that is up.
		const float mark = high * away;
		AddLine(lines, at(away, -mark / 4, mark), at(away, 0, mark * 1.3f));
		AddLine(lines, at(away, mark / 4, mark), at(away, 0, mark * 1.3f));
	}

	std::vector<LevelLines> CameraCones(bool in_picture)
	{
		constexpr float LENGTH = 64;
		const int wanted = static_cast<int>(Number(cvars.cones, 0, 2)); // None, the selected one or all.
		if (wanted == 0 || Enabled(cvars.hide_hud))
			return {};
		std::vector<float> selected, others;
		const auto current = Selected();
		if (current && !(in_picture && !freecam::camera)) {
			// It can be on its way from another one.
			const bool moves = shown && !freecam::camera;
			AddCone(selected, moves ? PathPoint{ shown->place, shown->fov } : PathPoint{ current->place, current->Fov() }, LENGTH);
		}
		if (wanted == 2)
			for (const auto& camera : cameras[Map()].All()) {
				// One that moves behind something is only there while it's selected.
				if ((current && camera.id == current->id) || camera.away || camera.follow.mode == Follow::Mode::BEHIND)
					continue;
				const auto now = path::Now(camera);
				AddCone(others, { now.place, now.Fov() }, LENGTH);
			}
		std::vector<LevelLines> all;
		if (!others.empty())
			all.push_back({ others, { 0.35f, 0.75f, 1, 1 }, 1 });
		if (!selected.empty())
			all.push_back({ selected, { 1, 0.69f, 0.1f, 1 }, 2 });
		return all;
	}
}
