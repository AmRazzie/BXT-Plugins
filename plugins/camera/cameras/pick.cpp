// Choosing what a camera follows with the pointer.

#include "scene.hpp"

#include <algorithm>
#include <cmath>

#include "game_menu.hpp"
#include "pages.hpp"
#include "style.hpp"

namespace camera
{
	namespace
	{
		void Frame(Canvas& canvas, const Area& area, int width, const Color& color)
		{
			canvas.Fill({ area.x, area.y, area.width, width }, color);
			canvas.Fill({ area.x, area.y + area.height - width, area.width, width }, color);
			canvas.Fill({ area.x, area.y + width, width, area.height - 2 * width }, color);
			canvas.Fill({ area.x + area.width - width, area.y + width, width, area.height - 2 * width }, color);
		}
	}

	void DrawNamedFrame(Canvas& canvas, const Area& area, const std::string& text)
	{
		Frame(canvas, area, 2, ACCENT);
		const int width = canvas.TextWidth(text) + 2 * GAP, height = canvas.line + 4;
		// Above it, or in it if there's no room.
		const Area label{ std::max(std::min(area.x + (area.width - width) / 2, canvas.width - width), 0),
			area.y >= height ? area.y - height : area.y + 2, width, height };
		canvas.Fill(label, DARK);
		canvas.Text(label.x + GAP, label.y + 2, text, ACCENT);
	}

	namespace pick
	{
		namespace
		{
			enum class State { OFF, STARTS, ON } state = State::OFF;
			int camera = 0;
			Follow::Mode mode = Follow::Mode::LOOK;

			struct Found
			{
				int entity;
				Area area; // On the screen.
				bool brush;
				int group; // Lower ones come first.
				float order; // The same, in a group.
				std::string name;
			};
			std::vector<Found> found; // The first one is what the player most likely means.
			int chosen = 0; // The entity that a click takes, or 0.
			// The mouse wheel goes through these until the pointer moves away.
			std::vector<int> wheel;
			float wheel_x = 0, wheel_y = 0;

			bool IsSprite(const std::string& model)
			{
				return model.size() > 4 && model.compare(model.size() - 4, 4, ".spr") == 0;
			}

			// Without a wall in between. Parts of the level are often in one themselves.
			bool Sees(const Vec3& eye, const Target& target)
			{
				if (target.brush) {
					const auto& to = target.center;
					const float x = to.x - eye.x, y = to.y - eye.y, z = to.z - eye.z;
					return (1 - game->Trace(eye, to)) * std::sqrt(x * x + y * y + z * z) <= target.radius + 1;
				}
				for (const float part : { 0.0f, 0.8f, -0.8f }) {
					auto to = target.center;
					to.z += target.half.z * part;
					if (game->Trace(eye, to) >= 1)
						return true;
				}
				return false;
			}

			// The rectangle around it, as far as it's in the view. Returns false if it isn't.
			bool OnScreen(const LabelView& from, const Target& target, Area& area)
			{
				float x, y;
				if (!PlaceInView(from, target.center, x, y) && !target.brush)
					return false;
				float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
				for (int corner = 0; corner < 8; ++corner) {
					const auto side = [&](int bit, float half) { return corner & bit ? half : -half; };
					const auto& middle = target.center;
					if (!PlaceInView(from, { middle.x + side(1, target.half.x), middle.y + side(2, target.half.y), middle.z + side(4, target.half.z) }, x, y))
						continue;
					left = std::min(left, x);
					right = std::max(right, x);
					top = std::min(top, y);
					bottom = std::max(bottom, y);
				}
				const auto& view = from.view;
				left = std::max(left, static_cast<float>(view.x));
				top = std::max(top, static_cast<float>(view.y));
				right = std::min(right, static_cast<float>(view.x + view.width));
				bottom = std::min(bottom, static_cast<float>(view.y + view.height));
				if (left >= right || top >= bottom)
					return false;
				// Small things that are far away still need a frame.
				constexpr float LEAST = 10;
				const float width = std::max(right - left, LEAST), height = std::max(bottom - top, LEAST);
				area = { static_cast<int>((left + right - width) / 2), static_cast<int>((top + bottom - height) / 2), static_cast<int>(width), static_cast<int>(height) };
				return true;
			}

			void Find(const LabelView* from, float x, float y, int screen_height)
			{
				found.clear();
				if (!from)
					return;
				const float reach = std::max(screen_height * 0.06f, 24.0f);
				const auto player = game->LocalPlayer();
				const auto& eye = from->view.origin;
				for (const int entity : last_visible) {
					Target target;
					Area area;
					if ((player && player->index == entity) || !game->FindTarget(entity, target) || IsSprite(target.model)
						|| !OnScreen(*from, target, area) || !Sees(eye, target))
						continue;
					const float beside = std::max({ area.x - x, x - (area.x + area.width), 0.0f }), above = std::max({ area.y - y, y - (area.y + area.height), 0.0f });
					const float away = std::hypot(beside, above);
					const auto& to = target.center;
					const float distance = std::sqrt((to.x - eye.x) * (to.x - eye.x) + (to.y - eye.y) * (to.y - eye.y) + (to.z - eye.z) * (to.z - eye.z));
					if (target.brush) {
						// They can be as big as a room, so the pointer has to be on them.
						if (away == 0)
							found.push_back({ entity, area, true, 2, static_cast<float>(area.width) * area.height, "part of the level" });
						continue;
					}
					const int group = away == 0 ? 0 : away <= reach ? 1 : 3;
					found.push_back({ entity, area, false, group, group == 0 ? distance : away, ModelText(target.model) });
				}
				std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) {
					return a.group != b.group ? a.group < b.group : a.order < b.order;
				});
			}

			const Found* Get(int entity)
			{
				const auto one = std::find_if(found.begin(), found.end(), [&](const Found& one) { return one.entity == entity; });
				return one == found.end() ? nullptr : &*one;
			}
		}

		std::string Start(const PlacedCamera& placed, Follow::Mode how)
		{
			if (KeysOff() || PluginHidden())
				return KeysOff() ? "Picking an entity needs the keybinds of plugins. Turn them on with bxt_plugins_keys 1."
					: "The camera plugin is hidden, so you can't pick an entity.";
			KeepFollowMode(placed, how);
			camera = placed.id;
			mode = how;
			// The menu may still do something with this click, so it's closed in the next frame.
			state = State::STARTS;
			return std::string("Now ") + HINT;
		}

		bool Starts()
		{
			return state == State::STARTS;
		}

		bool Active()
		{
			return state == State::ON;
		}

		void Begin()
		{
			state = State::ON;
			found.clear();
			wheel.clear();
			chosen = 0;
		}

		void Stop()
		{
			state = State::OFF;
		}

		bool Possible()
		{
			const auto placed = Selected();
			return placed && placed->id == camera && !KeysOff() && !PluginHidden();
		}

		void Step(int direction)
		{
			if (wheel.empty()) {
				for (const auto& one : found)
					wheel.push_back(one.entity);
				PointerPlace(wheel_x, wheel_y);
			}
			// Some of them can be gone by now.
			const int count = static_cast<int>(wheel.size());
			const auto now = std::find(wheel.begin(), wheel.end(), chosen);
			int at = now == wheel.end() ? (direction > 0 ? -1 : count) : static_cast<int>(now - wheel.begin());
			for (int i = 0; i < count; ++i) {
				at = (at + direction + count) % count;
				if (Get(wheel[at])) {
					chosen = wheel[at];
					return;
				}
			}
		}

		std::string Choose()
		{
			if (!chosen)
				return "";
			const auto number = std::to_string(chosen);
			return RunCommand(FollowCommand, { number.c_str(), mode == Follow::Mode::BEHIND ? "behind" : "look" });
		}

		void Draw(Canvas& canvas)
		{
			constexpr float KEEPS = 12; // The mouse can move a bit while the player turns the wheel.
			float x, y;
			PointerPlace(x, y);
			Find(ViewAt(x, y), x, y, canvas.height);
			if (!wheel.empty() && (std::hypot(x - wheel_x, y - wheel_y) > KEEPS || !Get(chosen)))
				wheel.clear();
			if (wheel.empty())
				chosen = !found.empty() && found.front().group < 3 ? found.front().entity : 0;

			for (const auto& one : found)
				if (!one.brush && one.entity != chosen)
					Frame(canvas, one.area, 1, { 1, 1, 1, 0.4f });
			const auto one = Get(chosen);
			if (!one)
				return;
			DrawNamedFrame(canvas, one->area, one->name + " (entity " + std::to_string(chosen) + ")");
		}
	}
}
