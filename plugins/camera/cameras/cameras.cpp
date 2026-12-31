#include "cameras.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "saved.hpp"

namespace camera
{
	namespace
	{
		bool Same(const Belongs& a, const Belongs& b)
		{
			return a.to == b.to && SameName(a.owner, b.owner);
		}
	}

	bool Belongs::Fits(const std::string& demo) const
	{
		switch (to) {
		case To::DEMO: return !demo.empty() && SameName(owner, demo);
		case To::FOLDER: return !demo.empty() && (owner.empty() || SameName(owner + '/', demo.substr(0, owner.size() + 1)));
		default: return true;
		}
	}

	bool CameraKey::operator==(const CameraKey& other) const
	{
		return Same(belongs, other.belongs) && SameName(map, other.map) && SameName(name, other.name);
	}

	bool PlacedCamera::Travels() const
	{
		// Other entities are only on one map.
		return belongs.to != Belongs::To::MAP && follow.mode == Follow::Mode::BEHIND && follow.Player();
	}

	void PlacedCamera::SetFollow(const Follow& new_follow)
	{
		// It waits where it is now.
		state = State::NEW;
		follow = new_follow;
		if (follow.entity)
			picked = follow;
		shot = {};
		behind = place;
		orbit = {};
	}

	void PlacedCamera::Land()
	{
		if (!flown)
			return;
		flown = false;
		if (follow.mode == Follow::Mode::BEHIND)
			place = behind;
		else
			start = place;
	}

	void PlacedCamera::Put(const Place& new_place)
	{
		place = new_place;
		path.runs = false;
		path.held = true;
		path.held_at = -1;
		state = State::NEW;
		flown = false;
		orbit = {};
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
		else
			Land();
		flown = false;
		state = State::NEW;
		shot = {};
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
		if (path.moves)
			return path.points.front().place;
		if (flown && follow.mode == Follow::Mode::LOOK)
			return place;
		return KeepsStart() ? start : flown && follow.mode == Follow::Mode::BEHIND ? behind : place;
	}

	void PlacedCamera::StopFollowing()
	{
		follow = {};
		state = State::NEW;
		flown = false;
		orbit = {};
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

	int NewCameraId()
	{
		static int last_id = 0;
		return ++last_id;
	}

	PlacedCamera* CameraList::Find(const std::string& name, const Belongs& belongs)
	{
		const auto same = std::find_if(all.begin(), all.end(), [&](const PlacedCamera& camera) {
			return SameName(camera.name, name) && Same(camera.belongs, belongs);
		});
		return same == all.end() ? nullptr : &*same;
	}

	std::vector<PlacedCamera> CameraList::Take(const std::function<bool(const PlacedCamera&)>& which)
	{
		std::vector<PlacedCamera> taken, rest;
		size_t new_selected = 0;
		for (size_t i = 0; i < all.size(); ++i) {
			if (i == selected)
				new_selected = rest.size();
			(which(all[i]) ? taken : rest).push_back(all[i]);
		}
		all = std::move(rest);
		selected = new_selected < all.size() ? new_selected : 0;
		return taken;
	}

	void CameraList::Insert(const PlacedCamera& camera)
	{
		all.push_back(camera);
	}

	PlacedCamera& CameraList::Add(const std::string& name, const Place& place, float fov, const FollowSettings& settings)
	{
		all.push_back({ NewCameraId(), name, place, fov, settings });
		selected = all.size() - 1;
		return all.back();
	}

	PlacedCamera& CameraList::Set(const std::string& name, const Place& place, float fov, const FollowSettings& settings, const Belongs& belongs)
	{
		if (const auto same = Find(name, belongs)) {
			same->Put(place);
			same->fov = fov;
			return *same;
		}
		const auto old = selected;
		const bool empty = all.empty();
		Add(name, place, fov, settings).belongs = belongs;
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
		const size_t first = !all.empty() && SameName(all[selected].name, name) ? selected + 1 : 0;
		for (size_t i = 0; i < all.size(); ++i) {
			const auto at = (first + i) % all.size();
			if (SameName(all[at].name, name)) {
				selected = at;
				return true;
			}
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
		for (auto& camera : all) {
			camera.Restart();
			camera.path.starts = true;
		}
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
