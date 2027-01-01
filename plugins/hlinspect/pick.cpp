#include "pick.hpp"

#include <algorithm>

#include <GL/gl.h>

namespace hli::pick
{
	namespace
	{
		constexpr float KEEPS = 12; // The mouse can move a bit while the player turns the wheel.
		constexpr int GAP = 8;

		struct Eyes
		{
			Vec3 origin, forward;
		};
		std::vector<Eyes> eyes; // Of the views in this frame.
		bool new_frame = true;

		struct Found
		{
			KnownMonster monster;
			Area area; // On the screen.
			float distance;
			// How likely the player means this one. Lower ones come first, and then the ones with the lower number.
			int group = 0;
			float order = 0;
		};
		struct View
		{
			Area area;
			std::vector<Found> found;
			int age = 0;
		};
		std::vector<View> views; // The later ones are in front.

		std::vector<Found> found; // In the view under the pointer. The first one is what the player most likely means.
		std::optional<KnownMonster> chosen;
		// The mouse wheel goes through these until the pointer moves away.
		std::vector<KnownMonster> wheel;
		float wheel_x = 0, wheel_y = 0, pointer_x = 0, pointer_y = 0;

		Area ViewArea()
		{
			bxt_screen screen;
			api->screen(plugin, &screen);
			if (!glIsEnabled(GL_SCISSOR_TEST))
				return { 0, 0, screen.width, screen.height };
			// The camera plugin only lets its labels be in the view. OpenGL counts from the bottom.
			GLint box[4], viewport[4];
			glGetIntegerv(GL_SCISSOR_BOX, box);
			glGetIntegerv(GL_VIEWPORT, viewport);
			const float scale_x = viewport[2] > 0 ? static_cast<float>(screen.width) / viewport[2] : 1,
				scale_y = viewport[3] > 0 ? static_cast<float>(screen.height) / viewport[3] : 1;
			return { static_cast<int>(std::lround((box[0] - viewport[0]) * scale_x)), static_cast<int>(std::lround((viewport[1] + viewport[3] - box[1] - box[3]) * scale_y)),
				static_cast<int>(std::lround(box[2] * scale_x)), static_cast<int>(std::lround(box[3] * scale_y)) };
		}

		// The eyes that see what is in front of them in the middle of this view.
		std::optional<Vec3> EyesOf(const Area& view)
		{
			for (const auto& one : eyes) {
				constexpr int CLOSE = 3;
				int x, y;
				if (game::ToScreen(one.origin + one.forward * 100, x, y) && std::abs(x - (view.x + view.width / 2)) <= CLOSE
					&& std::abs(y - (view.y + view.height / 2)) <= CLOSE)
					return one.origin;
			}
			return std::nullopt;
		}

		// Without a wall in between.
		bool Sees(const Vec3& from, const Monster& monster)
		{
			const auto middle = monster.origin + (monster.mins + monster.maxs) * 0.5f;
			const float half = (monster.maxs.z - monster.mins.z) / 2;
			for (const float part : { 0.0f, 0.8f, -0.8f })
				if (game::Trace(from, middle + Vec3{ 0, 0, half * part }) >= 1)
					return true;
			return false;
		}

		// The rectangle around it, as far as it's in the view. Returns false if it isn't.
		bool OnScreen(const Area& view, const Monster& monster, Area& area)
		{
			int x, y;
			if (!game::ToScreen(monster.origin + (monster.mins + monster.maxs) * 0.5f, x, y))
				return false;
			float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
			for (int corner = 0; corner < 8; ++corner) {
				const auto side = [&](int bit, float min, float max) { return corner & bit ? max : min; };
				if (!game::ToScreen(monster.origin + Vec3{ side(1, monster.mins.x, monster.maxs.x), side(2, monster.mins.y, monster.maxs.y),
						side(4, monster.mins.z, monster.maxs.z) }, x, y))
					continue;
				left = std::min(left, static_cast<float>(x));
				right = std::max(right, static_cast<float>(x));
				top = std::min(top, static_cast<float>(y));
				bottom = std::max(bottom, static_cast<float>(y));
			}
			left = std::max(left, static_cast<float>(view.x));
			top = std::max(top, static_cast<float>(view.y));
			right = std::min(right, static_cast<float>(view.x + view.width));
			bottom = std::min(bottom, static_cast<float>(view.y + view.height));
			if (left > right || top > bottom)
				return false;
			// Small things that are far away still need a frame.
			constexpr float LEAST = 10;
			const float width = std::max(right - left, LEAST), height = std::max(bottom - top, LEAST);
			area = { static_cast<int>((left + right - width) / 2), static_cast<int>((top + bottom - height) / 2), static_cast<int>(width), static_cast<int>(height) };
			return true;
		}

		const Found* Get(const std::optional<KnownMonster>& monster)
		{
			for (const auto& one : found)
				if (monster && one.monster.Same(*monster))
					return &one;
			return nullptr;
		}

		void Update(float x, float y, int screen_height)
		{
			pointer_x = x;
			pointer_y = y;
			found.clear();
			for (auto view = views.rbegin(); view != views.rend(); ++view)
				if (view->area.Has(x, y)) {
					found = view->found;
					break;
				}
			const float reach = std::max(screen_height * 0.06f, 24.0f);
			for (auto& one : found) {
				const float beside = std::max({ one.area.x - x, x - (one.area.x + one.area.width), 0.0f }), above = std::max({ one.area.y - y, y - (one.area.y + one.area.height), 0.0f });
				const float away = std::sqrt(beside * beside + above * above);
				one.group = away == 0 ? 0 : away <= reach ? 1 : 2;
				one.order = away == 0 ? one.distance : away;
			}
			std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.group != b.group ? a.group < b.group : a.order < b.order; });

			const float right = x - wheel_x, down = y - wheel_y;
			if (!wheel.empty() && (std::sqrt(right * right + down * down) > KEEPS || !Get(chosen)))
				wheel.clear();
			if (!wheel.empty())
				return;
			chosen.reset();
			if (!found.empty() && found[0].group < 2)
				chosen = found[0].monster;
		}

		void Frame(Canvas& canvas, const Area& area, int width, const Color& color)
		{
			canvas.Fill({ area.x, area.y, area.width, width }, color);
			canvas.Fill({ area.x, area.y + area.height - width, area.width, width }, color);
			canvas.Fill({ area.x, area.y + width, width, area.height - 2 * width }, color);
			canvas.Fill({ area.x + area.width - width, area.y + width, width, area.height - 2 * width }, color);
		}
	}

	void KeepEyes()
	{
		if (new_frame)
			eyes.clear();
		new_frame = false;
		// The matrix turns the level and moves it to the eyes, so this is the other way around.
		float m[16];
		glGetFloatv(GL_MODELVIEW_MATRIX, m);
		const auto back = [&](int row) { return m[row] * m[12] + m[row + 1] * m[13] + m[row + 2] * m[14]; };
		eyes.push_back({ { -back(0), -back(4), -back(8) }, { -m[2], -m[6], -m[10] } });
	}

	void FindInView()
	{
		View view;
		view.area = ViewArea();
		const auto from = EyesOf(view.area);
		for (const auto& monster : Everyone()) {
			Area area;
			// The ones that are always hidden would only be in the way.
			if ((!monster.tracked && HiddenAsDead(monster)) || !OnScreen(view.area, monster, area) || (from && !Sees(*from, monster)))
				continue;
			// If the eyes aren't known, the biggest one is usually the closest.
			view.found.push_back({ monster, area, from ? (monster.origin - *from).Length() : -static_cast<float>(area.height) });
		}
		const auto same = std::find_if(views.begin(), views.end(), [&](const View& other) {
			return other.area.x == view.area.x && other.area.y == view.area.y && other.area.width == view.area.width && other.area.height == view.area.height;
		});
		if (same == views.end())
			views.push_back(view);
		else
			*same = view;
	}

	void EndFrame()
	{
		new_frame = true;
		// The views of cameras can come after this, so they stay a bit longer.
		constexpr int LONGEST = 2;
		for (auto& view : views)
			++view.age;
		views.erase(std::remove_if(views.begin(), views.end(), [&](const View& view) { return view.age >= LONGEST; }), views.end());
	}

	void Reset()
	{
		views.clear();
		found.clear();
		wheel.clear();
		chosen.reset();
	}

	void Step(int direction)
	{
		if (wheel.empty()) {
			for (const auto& one : found)
				wheel.push_back(one.monster);
			wheel_x = pointer_x;
			wheel_y = pointer_y;
		}
		// Some of them can be gone by now.
		const int count = static_cast<int>(wheel.size());
		int at = static_cast<int>(std::find_if(wheel.begin(), wheel.end(), [](const auto& one) { return chosen && one.Same(*chosen); }) - wheel.begin());
		if (at == count)
			at = direction > 0 ? -1 : count;
		for (int i = 0; i < count; ++i) {
			at = (at + direction + count) % count;
			if (Get(wheel[at])) {
				chosen = wheel[at];
				return;
			}
		}
	}

	std::optional<KnownMonster> Chosen()
	{
		return chosen;
	}

	void Draw(Canvas& canvas, float x, float y)
	{
		Update(x, y, canvas.height);
		const auto best = Get(chosen);
		for (const auto& one : found)
			if (&one != best)
				Frame(canvas, one.area, 1, one.monster.tracked ? GREEN : Color{ 1, 1, 1, 0.4f });
		if (!best)
			return;
		const auto& area = best->area;
		Frame(canvas, area, 2, ACCENT);
		const auto text = std::to_string(best->monster.index) + ": " + best->monster.text + (best->monster.tracked ? " (tracked)" : "");
		const int width = canvas.TextWidth(text) + 2 * GAP, height = canvas.line + 4;
		// Above it, or in it if there's no room.
		const Area label{ std::max(std::min(area.x + (area.width - width) / 2, canvas.width - width), 0), area.y >= height ? area.y - height : area.y + 2, width, height };
		canvas.Fill(label, DARK);
		canvas.Text(label.x + GAP, label.y + 2, text, ACCENT);
	}
}
