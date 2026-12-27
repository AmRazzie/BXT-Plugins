// The way of a camera through its points, without the game.

#include "cameras.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <utility>

namespace camera
{
	namespace
	{
		// The place, the angles without the roll, and the field of view.
		using Values = std::array<double, 6>;

		// From one point to another, with the shorter way around for the angle.
		Values Way(const PathPoint& from, const PathPoint& to)
		{
			const auto& a = from.place;
			const auto& b = to.place;
			return { b.origin.x - a.origin.x, b.origin.y - a.origin.y, b.origin.z - a.origin.z, b.angles.x - a.angles.x,
				std::remainder(static_cast<double>(b.angles.y) - a.angles.y, 360.0), to.fov - from.fov };
		}

		double Length(const Values& values, size_t first, size_t count)
		{
			double sum = 0;
			for (size_t i = first; i < first + count; ++i)
				sum += values[i] * values[i];
			return std::sqrt(sum);
		}

		// How fast it is at a point, from its speed on the way there and after it. The part with the shorter time counts more.
		Values Speed(const Values& before, double before_time, const Values& after, double after_time)
		{
			Values slow_before, slow_after, speed;
			for (size_t i = 0; i < speed.size(); ++i) {
				slow_before[i] = before[i] / before_time;
				slow_after[i] = after[i] / after_time;
				speed[i] = (slow_before[i] * after_time + slow_after[i] * before_time) / (before_time + after_time);
			}
			// If it's much faster on one side, it would go too far there and come back. If it stands still, it really does.
			const std::pair<size_t, size_t> parts[] = { { 0, 3 }, { 3, 2 }, { 5, 1 } };
			for (const auto& part : parts) {
				const double most = 3 * std::min(Length(slow_before, part.first, part.second), Length(slow_after, part.first, part.second));
				const double length = Length(speed, part.first, part.second);
				for (size_t i = part.first; length > most && i < part.first + part.second; ++i)
					speed[i] *= most / length;
			}
			return speed;
		}
	}

	bool Path::Closed() const
	{
		if (points.size() < 3)
			return false;
		const auto way = Way(points.front(), points.back());
		return Length(way, 0, 3) < 1 && Length(way, 3, 3) < 0.5;
	}

	PathPoint Path::At(double at, bool round) const
	{
		if (points.empty())
			return {};
		if (points.size() == 1 || at <= points.front().time)
			return points.front();
		if (at >= points.back().time)
			return points.back();
		const auto after = std::upper_bound(points.begin(), points.end(), at, [](double time, const PathPoint& point) { return time < point.time; });
		const size_t number = after - points.begin() - 1, last = points.size() - 1;
		const auto way = [&](size_t from) { return Way(points[from], points[from + 1]); };
		const auto seconds = [&](size_t from) { return points[from + 1].time - points[from].time; };
		const auto speed = [&](size_t point) {
			// It starts and stops softly, except when it goes around and around.
			const bool end = point == 0 || point == last;
			if (end && !(round && Closed()))
				return Values{};
			const size_t before = end ? last - 1 : point - 1, next = end ? 0 : point;
			return Speed(way(before), seconds(before), way(next), seconds(next));
		};

		const auto& from = points[number];
		const double time = seconds(number), part = (at - from.time) / time;
		const auto start = speed(number), stop = speed(number + 1), all = way(number);
		Values now;
		for (size_t i = 0; i < now.size(); ++i) {
			const double a = start[i] * time, b = stop[i] * time;
			now[i] = part * (a + part * (3 * all[i] - 2 * a - b + part * (a + b - 2 * all[i])));
		}
		const auto add = [&](float value, size_t i) { return static_cast<float>(value + now[i]); };
		return { { { add(from.place.origin.x, 0), add(from.place.origin.y, 1), add(from.place.origin.z, 2) },
			{ add(from.place.angles.x, 3), static_cast<float>(std::remainder(from.place.angles.y + now[4], 360.0)), 0 } }, add(from.fov, 5), at };
	}

	size_t Path::Add(const PathPoint& point)
	{
		const auto near_time = std::find_if(points.begin(), points.end(), [&](const PathPoint& other) {
			return std::abs(other.time - point.time) < SHORTEST;
		});
		const size_t number = near_time != points.end() ? near_time - points.begin()
			: std::upper_bound(points.begin(), points.end(), point.time, [](double time, const PathPoint& other) { return time < other.time; }) - points.begin();
		if (near_time != points.end())
			points[number] = { point.place, point.fov, near_time->time };
		else
			points.insert(points.begin() + number, point);
		return current = number;
	}

	void Path::SetSeconds(size_t number, double seconds)
	{
		const double change = points[number - 1].time + std::max(seconds, SHORTEST) - points[number].time;
		for (size_t i = number; i < points.size(); ++i)
			points[i].time += change;
	}

	void Path::Remove(size_t number)
	{
		// The ones after it in the game come as many seconds after the one before them as they did.
		const double gone = demo || number + 1 >= points.size() ? 0 : number > 0 ? points[number].time - points[number - 1].time : points[1].time;
		points.erase(points.begin() + number);
		for (size_t i = number; i < points.size(); ++i)
			points[i].time -= gone;
		current = std::min(current, points.empty() ? 0 : points.size() - 1);
	}
}
