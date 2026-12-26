#include "cameras.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "saved.hpp"

namespace camera
{
	void PlacedCamera::Put(const Place& new_place)
	{
		place = new_place;
		state = State::NEW;
		if (follow.mode == Follow::Mode::BEHIND)
			follow = {};
	}

	void PlacedCamera::Lock()
	{
		locked = true;
		home = place;
	}

	void PlacedCamera::Restart()
	{
		if (KeepsStart())
			place = start;
		state = State::NEW;
	}

	bool PlacedCamera::KeepsStart() const
	{
		return state != State::NEW && follow.mode != Follow::Mode::OFF
			&& (settings.wait != 0 || settings.stop != FollowSettings::KEEP);
	}

	bool PlacedCamera::Watch(bool sees, double passed)
	{
		if (state != State::FOLLOWS || settings.stop == FollowSettings::KEEP || sees) {
			hidden_seconds = 0;
			return false;
		}
		hidden_seconds += passed;
		if (hidden_seconds <= settings.stop_time)
			return false;
		hidden_seconds = 0;
		state = State::LOST;
		if (settings.stop == FollowSettings::RETURN)
			place = start;
		return true;
	}

	const Place& PlacedCamera::OwnPlace() const
	{
		if (locked)
			return home;
		return KeepsStart() ? start : place;
	}

	void PlacedCamera::StopFollowing()
	{
		follow = {};
		state = State::NEW;
		if (locked)
			place = home;
	}

	std::string CameraList::FreeName() const
	{
		for (int number = 1;; ++number) {
			const auto name = std::to_string(number);
			if (!HasName(name))
				return name;
		}
	}

	bool CameraList::HasName(const std::string& name) const
	{
		return std::any_of(all.begin(), all.end(), [&](const PlacedCamera& camera) { return SameName(camera.name, name); });
	}

	PlacedCamera& CameraList::Add(const std::string& name, const Place& place, float fov, const FollowSettings& settings)
	{
		static int last_id = 0;
		all.push_back({ ++last_id, name, place, fov, settings });
		selected = all.size() - 1;
		return all.back();
	}

	PlacedCamera& CameraList::Set(const std::string& name, const Place& place, float fov, const FollowSettings& settings)
	{
		const auto same = std::find_if(all.begin(), all.end(), [&](const PlacedCamera& camera) { return SameName(camera.name, name); });
		if (same != all.end()) {
			same->Put(place);
			same->fov = fov;
			return *same;
		}
		const auto old = selected;
		const bool empty = all.empty();
		Add(name, place, fov, settings);
		selected = empty ? 0 : old;
		return all.back();
	}

	bool CameraList::Rename(const std::string& name)
	{
		for (size_t i = 0; i < all.size(); ++i)
			if (i != selected && SameName(all[i].name, name))
				return false;
		if (!all.empty())
			all[selected].name = name;
		return true;
	}

	bool CameraList::Select(const std::string& name)
	{
		for (size_t i = 0; i < all.size(); ++i)
			if (SameName(all[i].name, name)) {
				selected = i;
				return true;
			}
		char* end;
		const auto number = std::strtoul(name.c_str(), &end, 10);
		if (name.empty() || *end || number < 1 || number > all.size())
			return false;
		selected = number - 1;
		return true;
	}

	void CameraList::Step(int direction)
	{
		if (!all.empty())
			selected = (selected + all.size() + direction) % all.size();
	}

	void CameraList::RestartAll()
	{
		for (auto& camera : all)
			camera.Restart();
	}

	void CameraList::RemoveSelected()
	{
		if (all.empty())
			return;
		all.erase(all.begin() + selected);
		selected = selected > 0 ? selected - 1 : 0;
	}

	void Glide::Start(const View& new_from, double new_seconds)
	{
		active = new_seconds > 0;
		from = new_from;
		seconds = new_seconds;
		elapsed = 0;
	}

	Glide::View Glide::Step(const View& to, double passed)
	{
		if (!active)
			return to;
		elapsed += passed;
		if (elapsed >= seconds) {
			active = false;
			return to;
		}

		// Starts and ends slowly.
		const auto part = static_cast<float>(elapsed / seconds);
		const float along = part * part * (3 - 2 * part);
		const auto between = [&](float a, float b) { return a + (b - a) * along; };
		// The shorter way around.
		const auto turn = [&](float a, float b) { return a + std::remainder(b - a, 360.0f) * along; };
		const auto& a = from.place;
		const auto& b = to.place;
		return {
			{
				{ between(a.origin.x, b.origin.x), between(a.origin.y, b.origin.y), between(a.origin.z, b.origin.z) },
				{ turn(a.angles.x, b.angles.x), turn(a.angles.y, b.angles.y), turn(a.angles.z, b.angles.z) },
			},
			between(from.fov, to.fov),
		};
	}

	float NextSpeed(float speed, int direction)
	{
		constexpr float SPEEDS[] = { MIN_SPEED, 0.2f, 0.3f, 0.5f, 0.75f, 1, 1.5f, 2, 3, 5, 7.5f, 10, 15, MAX_SPEED };
		float next = direction > 0 ? MAX_SPEED : MIN_SPEED;
		for (const float other : SPEEDS) {
			if (direction > 0 && other > speed * 1.001f)
				return other;
			if (direction < 0 && other < speed * 0.999f)
				next = other;
		}
		return next;
	}
}
