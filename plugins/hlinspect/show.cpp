// From HLInspect, licensed under the GNU GPL version 3. See LICENSE.txt.

#include "show.hpp"

#include <algorithm>
#include <map>

#include "demo.hpp"
#include "known.hpp"
#include "menu.hpp"
#include "names.hpp"
#include "pages.hpp"
#include "smooth.hpp"

namespace hli::show
{
	namespace
	{
		constexpr float PI = 3.14159265f;

		struct Rgb
		{
			int r, g, b;
		};
		constexpr Rgb WHITE_TEXT{ 255, 255, 255 }, ORANGE{ 255, 180, 30 }, GREEN{ 0, 255, 0 }, YELLOW{ 255, 255, 0 }, SQUAD{ 255, 230, 80 };

		void WriteText(int x, int y, const std::string& text, const Rgb& color)
		{
			const float parts[] = { color.r / 255.0f, color.g / 255.0f, color.b / 255.0f };
			api->draw_text(plugin, x, y, text.c_str(), parts);
		}

		// Where the text of a monster starts. Returns false if the view doesn't show the monster. That's at its feet, but a
		// camera can see only the rest of it.
		bool TextPlace(const bxt_screen& screen, const Vec3& origin, const Monster& monster, int& x, int& y)
		{
			bool any = false;
			for (const float height : { 0.0f, (monster.mins.z + monster.maxs.z) / 2, monster.maxs.z, monster.mins.z }) {
				int now_x, now_y;
				if (!game::ToScreen(origin + Vec3{ 0, 0, height }, now_x, now_y))
					continue;
				const bool inside = now_x >= 0 && now_x < screen.width && now_y >= 0 && now_y < screen.height;
				// Otherwise a part of the text can still be on the screen.
				if (inside || !any) {
					x = now_x;
					y = now_y;
				}
				any = true;
				if (inside)
					break;
			}
			return any;
		}

		void DrawMonster(const bxt_screen& screen, int x, int y, const KnownMonster& monster)
		{
			if (!monster.state)
				return;
			const auto line = [&](const std::string& text, const Rgb& color = ORANGE) {
				WriteText(x, y, text, color);
				y += screen.line_height;
			};
			// The commands take the number, so it's there to see when there are many monsters.
			line(On(cvars.track_all) ? std::to_string(monster.index) + ": " + monster.text : monster.text, WHITE_TEXT);
			line("State: " + StateName(*monster.state), GREEN);
			if (const auto& nihilanth = monster.nihilanth) {
				// It has no schedules or tasks.
				line("Level: " + std::to_string(nihilanth->level) + ", irritation: " + std::to_string(nihilanth->irritation) + ", spheres: "
					+ std::to_string(nihilanth->spheres));
			} else {
				if (monster.schedule)
					line("Schedule: " + *monster.schedule);
				if (monster.task)
					line("Task: " + TaskName(*monster.task) + " (" + Short(monster.task_data) + ")");
			}
			if (monster.angles)
				line(Short(monster.angles->x) + " " + Short(monster.angles->y));
			line(Short(monster.origin.x) + " " + Short(monster.origin.y) + " " + Short(monster.origin.z));
			if (monster.interruptible)
				line(*monster.interruptible ? "Interruptible" : "Uninterruptible");
			line(monster.pvs.value_or(false) ? "In PVS" : "Not in PVS", YELLOW);
			if (On(cvars.squads) && monster.leader)
				line(*monster.leader == monster.index ? "Squad leader" : "Squad of " + std::to_string(*monster.leader), SQUAD);
			if (On(cvars.spawnflags) && monster.spawnflags) {
				std::string flags;
				for (const auto& flag : SpawnFlags(monster.classname, *monster.spawnflags))
					flags += (flags.empty() ? "" : ", ") + std::to_string(flag.value) + " " + flag.name;
				line("Spawn flags: " + (flags.empty() ? "none" : flags));
			}
		}

		std::vector<game::Sound> Sounds()
		{
			return InDemo() ? demo::TheLevel().sounds : game::Sounds();
		}

		// Drawing in the level.

		void Color(int r, int g, int b, int a = 255)
		{
			const float parts[] = { r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f };
			api->draw_color(plugin, parts);
		}

		void Draw(bxt_primitive primitive, const std::vector<Vec3>& points)
		{
			if (!points.empty())
				api->draw_vertices(plugin, primitive, &points[0].x, points.size());
		}

		void Pyramid(const Vec3& origin, float width, float height)
		{
			const float half = width / 2;
			const auto at = [&](float x, float y) { return origin + Vec3{ x, y, 0 }; };
			const Vec3 base[] = { at(-half, -half), at(-half, half), at(half, half), at(half, -half) }, top = origin + Vec3{ 0, 0, height };
			std::vector<Vec3> points;
			for (int i = 0; i < 4; ++i) {
				points.push_back(base[i]);
				points.push_back(base[(i + 1) % 4]);
				points.push_back(top);
			}
			for (const int i : { 0, 2, 1, 0, 3, 2 })
				points.push_back(base[i]);
			Draw(BXT_TRIANGLES, points);
		}

		Vec3 Corner(const Vec3& mins, const Vec3& maxs, int corner)
		{
			return { corner & 1 ? maxs.x : mins.x, corner & 2 ? maxs.y : mins.y, corner & 4 ? maxs.z : mins.z };
		}

		void Box(const Vec3& mins, const Vec3& maxs)
		{
			std::vector<Vec3> points;
			for (const int corner : { 0, 1, 3, 2, 4, 6, 7, 5, 0, 4, 5, 1, 2, 3, 7, 6, 0, 2, 6, 4, 1, 5, 7, 3 })
				points.push_back(Corner(mins, maxs, corner));
			Draw(BXT_QUADS, points);
		}

		void WireBox(const Vec3& mins, const Vec3& maxs)
		{
			std::vector<Vec3> points;
			for (const int axis : { 1, 2, 4 })
				for (int corner = 0; corner < 8; ++corner)
					if (!(corner & axis)) {
						points.push_back(Corner(mins, maxs, corner));
						points.push_back(Corner(mins, maxs, corner | axis));
					}
			Draw(BXT_LINES, points);
		}

		void Sphere(const Vec3& origin, float radius)
		{
			constexpr int AROUND = 24, RINGS = 24;
			const auto at = [&](int ring, int side) {
				const float up = PI * ring / RINGS, turn = 2 * PI * side / AROUND;
				return origin + Vec3{ std::sin(up) * std::cos(turn), std::sin(up) * std::sin(turn), std::cos(up) } * radius;
			};
			std::vector<Vec3> points;
			for (int ring = 0; ring < RINGS; ++ring)
				for (int side = 0; side < AROUND; ++side)
					for (const auto& point : { at(ring, side), at(ring + 1, side), at(ring + 1, side + 1), at(ring, side + 1) })
						points.push_back(point);
			Draw(BXT_QUADS, points);
		}

		void AddLine(std::vector<Vec3>& points, const Vec3& from, const Vec3& to)
		{
			points.push_back(from);
			points.push_back(to);
		}

		void DrawNodes()
		{
			const auto draw = [](const std::vector<Vec3>& nodes, const std::vector<Vec3>& links, const std::vector<Vec3>& boxes) {
				Color(255, 0, 255, 51);
				for (const auto& node : nodes)
					Pyramid(node, 10, 20);
				if (!On(cvars.node_links))
					return;
				Draw(BXT_LINES, links);
				for (size_t i = 0; i + 1 < boxes.size(); i += 2)
					Box(boxes[i], boxes[i + 1]);
			};
			if (InDemo()) {
				const auto& level = demo::TheLevel();
				draw(level.nodes, level.links, level.boxes);
				return;
			}
			const auto& graph = game::Nodes();
			draw(graph.nodes, graph.links, scene::NodeBoxes(graph));
		}

		void DrawScripts()
		{
			Color(255, 0, 0, 51);
			for (const auto& script : AllScripts()) {
				if (script.interruptible.value_or(false))
					Pyramid(script.origin + Vec3{ 0, 0, 20 }, 10, -20); // Upside down.
				else
					Pyramid(script.origin, 10, 20);
				if (script.radius && (AllRadius() || ShowsRadius(script)))
					Sphere(script.origin, *script.radius);
			}
		}

		// Three circles around every sound, as far as monsters with normal hearing hear it.
		void DrawSoundRanges()
		{
			constexpr int CIRCLE = 32;
			std::vector<Vec3> points;
			for (const auto& sound : Sounds()) {
				if (sound.volume <= 0)
					continue;
				const auto at = [&](int step, int circle) {
					const float a = std::cos(2 * PI * step / CIRCLE) * sound.volume, b = std::sin(2 * PI * step / CIRCLE) * sound.volume;
					return sound.origin + (circle == 0 ? Vec3{ a, b, 0 } : circle == 1 ? Vec3{ a, 0, b } : Vec3{ 0, a, b });
				};
				for (int step = 0; step < CIRCLE; ++step)
					for (int circle = 0; circle < 3; ++circle)
						AddLine(points, at(step, circle), at(step + 1, circle));
			}
			Color(255, 180, 30);
			Draw(BXT_LINES, points);
		}

		// Yellow lines from the monsters to the leaders of their squads, and a pyramid above each leader.
		void DrawSquads(const std::vector<KnownMonster>& all, const std::vector<const KnownMonster*>& members)
		{
			std::vector<Vec3> points;
			Color(SQUAD.r, SQUAD.g, SQUAD.b, 130);
			for (const auto member : members)
				for (const auto& leader : all) {
					if (leader.index != *member->leader)
						continue;
					if (leader.index == member->index)
						Pyramid(leader.origin + Vec3{ 0, 0, leader.maxs.z + 24 }, 10, -16);
					else
						AddLine(points, member->origin + (member->mins + member->maxs) * 0.5f, leader.origin + (leader.mins + leader.maxs) * 0.5f);
				}
			api->draw_line_width(plugin, 3);
			Draw(BXT_LINES, points);
			api->draw_line_width(plugin, 1);
		}

		void DrawMonsters()
		{
			const bool routes = On(cvars.routes), scripts = On(cvars.cine) && On(cvars.cine_possess), sounds = On(cvars.sound_links),
				squads = On(cvars.squads), boxes = On(cvars.bbox);
			if (!routes && !scripts && !sounds && !squads && !boxes)
				return;
			const auto all = Everyone({ false, routes, scripts, sounds, squads });
			std::vector<Vec3> route_lines, script_lines, sound_lines;
			std::vector<const KnownMonster*> members;
			for (const auto& monster : all) {
				if (!monster.tracked && HiddenAsDead(monster))
					continue;
				if (boxes) {
					// These are more accurate than absmin and absmax, for example for alien grunts.
					Color(0, 255, 0);
					WireBox(monster.origin + monster.mins, monster.origin + monster.maxs);
				}
				if (scripts && monster.script)
					AddLine(script_lines, *monster.script, monster.origin);
				// The filters are only for the rest.
				if (!monster.tracked && LeftOut(monster))
					continue;
				if (routes)
					for (size_t i = 1; i < monster.route.size(); ++i)
						AddLine(route_lines, monster.route[i - 1], monster.route[i]);
				if (sounds && monster.sound)
					AddLine(sound_lines, monster.origin, *monster.sound);
				if (squads && monster.leader)
					members.push_back(&monster);
			}
			api->draw_line_width(plugin, 4);
			Color(0, 255, 0);
			Draw(BXT_LINES, route_lines);
			Color(255, 0, 0);
			Draw(BXT_LINES, script_lines);
			api->draw_line_width(plugin, 3);
			Color(128, 204, 255);
			Draw(BXT_LINES, sound_lines);
			api->draw_line_width(plugin, 1);
			DrawSquads(all, members);
		}

		// What TrackMiddle() asked for.
		bool wants_middle = false;
		std::string middle_name;
		bool has_middle_name = false;

		std::optional<KnownMonster> InMiddle()
		{
			bxt_screen screen;
			api->screen(plugin, &screen);
			const float middle_x = screen.width / 2.0f, middle_y = screen.height / 2.0f, margin = screen.height / 50.0f;
			std::optional<KnownMonster> best;
			float best_height = 0;
			for (const auto& monster : Everyone()) {
				float left = 1e9f, right = -1e9f, top = 1e9f, bottom = -1e9f;
				bool behind = false;
				for (int corner = 0; corner < 8 && !behind; ++corner) {
					int x, y;
					behind = !game::ToScreen(monster.origin + Corner(monster.mins, monster.maxs, corner), x, y);
					if (behind)
						break;
					left = std::min(left, static_cast<float>(x));
					right = std::max(right, static_cast<float>(x));
					top = std::min(top, static_cast<float>(y));
					bottom = std::max(bottom, static_cast<float>(y));
				}
				const bool inside = left - margin <= middle_x && middle_x <= right + margin && top - margin <= middle_y && middle_y <= bottom + margin;
				// The largest one is usually the closest.
				if (!behind && inside && bottom - top >= best_height) {
					best = monster;
					best_height = bottom - top;
				}
			}
			return best;
		}
	}

	void Labels()
	{
		if (On(cvars.hide))
			return;
		bxt_screen screen;
		api->screen(plugin, &screen);
		for (auto& monster : Everyone()) {
			if (!HasText(monster))
				continue;
			const auto place = smooth::Origin(monster.id, monster.origin, monster.step, GameTime());
			int x, y;
			// Reading what a monster thinks takes longer, so only for the ones on the screen.
			if (TextPlace(screen, place, monster, x, y) && ReadMind(monster))
				DrawMonster(screen, x, y, monster);
		}
		if (On(cvars.sounds))
			for (const auto& sound : Sounds()) {
				int x, y;
				if (game::ToScreen(sound.origin, x, y))
					WriteText(x, y, SoundName(sound.kind), ORANGE);
			}
	}

	void World()
	{
		api->draw_line_width(plugin, 1);
		if (const auto selected = pages::Selected()) {
			Color(255, 176, 26);
			api->draw_line_width(plugin, 3);
			WireBox(selected->origin + selected->mins, selected->origin + selected->maxs);
			api->draw_line_width(plugin, 1);
		}
		if (On(cvars.hide))
			return;
		if (On(cvars.nodes))
			DrawNodes();
		if (On(cvars.cine))
			DrawScripts();
		DrawMonsters();
		if (On(cvars.sound_range))
			DrawSoundRanges();
		if (On(cvars.bigmomma)) {
			Color(204, 102, 179);
			for (const auto& origin : InDemo() ? demo::TheLevel().bigmomma : scene::BigMomma())
				Pyramid(origin, 50, 100);
		}
	}

	void TrackMiddle(const std::string* name)
	{
		wants_middle = true;
		has_middle_name = name != nullptr;
		middle_name = name ? *name : "";
	}

	void Hud()
	{
		if (!wants_middle)
			return;
		wants_middle = false;
		if (!InDemo())
			return;
		const auto monster = InMiddle();
		if (!monster) {
			Print("Aim at a monster.");
			return;
		}
		Track(*monster, true);
		if (has_middle_name)
			Rename(*monster, middle_name);
		if (const auto now = Again(*monster))
			Print("Tracking " + std::to_string(now->index) + ": " + now->text);
	}
}
