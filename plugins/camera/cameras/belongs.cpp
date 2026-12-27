// The cameras of demos and of folders with demos.

#include "scene.hpp"

#include <utility>

#include "demo.hpp"

namespace camera
{
	std::vector<PlacedCamera> unused_cameras;
	std::vector<CameraKey> removed_cameras;

	namespace
	{
		std::string last_demo, last_map;
		int last_selected = 0; // In the demo.

		bool IsKnown(const CameraKey& key)
		{
			const auto is = [&](const PlacedCamera& camera) {
				return (camera.saved_as && *camera.saved_as == key) || CameraKey{ camera.belongs, camera.map, camera.name } == key;
			};
			if (std::find(removed_cameras.begin(), removed_cameras.end(), key) != removed_cameras.end()
				|| std::any_of(unused_cameras.begin(), unused_cameras.end(), is))
				return true;
			return std::any_of(cameras.begin(), cameras.end(), [&](const auto& list) {
				return std::any_of(list.second.All().begin(), list.second.All().end(), is);
			});
		}

		// The ones that changed since they were loaded stay as they are.
		void LoadFor(const std::string& demo)
		{
			for (const auto& camera : saved->All())
				if (camera.belongs.to != Belongs::To::MAP && camera.belongs.Fits(demo) && !IsKnown(camera.Key()))
					unused_cameras.push_back(FromFile(camera));
		}

		void PutAway(PlacedCamera camera, const std::string& map)
		{
			if (!camera.away || !camera.Travels()) {
				camera.map = map;
				camera.own = camera.OwnPlace();
			}
			camera.Restart();
			unused_cameras.push_back(std::move(camera));
		}

		void SelectBest(CameraList& list)
		{
			using To = Belongs::To;
			const auto& all = list.All();
			const auto find = [&](const auto& which) { return std::find_if(all.begin(), all.end(), which); };
			auto best = find([](const PlacedCamera& camera) { return camera.id == last_selected; });
			for (const auto to : { To::DEMO, To::FOLDER })
				if (best == all.end())
					best = find([&](const PlacedCamera& camera) { return camera.belongs.to == to; });
			if (best != all.end())
				list.SelectAt(best - all.begin());
		}
	}

	std::string CurrentDemo()
	{
		if (!game->PlayingDemo())
			return "";
		auto name = demo::name;
		std::replace(name.begin(), name.end(), '\\', '/');
		if (name.size() > 4 && SameName(name.substr(name.size() - 4), ".dem"))
			name.resize(name.size() - 4);
		return name;
	}

	std::string BelongsText(const Belongs& belongs)
	{
		switch (belongs.to) {
		case Belongs::To::DEMO: return "the demo " + belongs.owner;
		case Belongs::To::FOLDER: return belongs.owner.empty() ? "all demos" : "the folder " + belongs.owner;
		default: return "the map";
		}
	}

	Belongs BelongsNow(Belongs::To to)
	{
		const auto demo = CurrentDemo();
		if (demo.empty() || to == Belongs::To::MAP)
			return {};
		const auto end = demo.rfind('/');
		return { to, to == Belongs::To::DEMO ? demo : end == std::string::npos ? "" : demo.substr(0, end) };
	}

	bool MoveBelongs(const std::string& old_demo, const std::string& new_demo)
	{
		const auto moves = [&](Belongs& belongs) {
			const bool is_old = belongs.to == Belongs::To::DEMO && SameName(belongs.owner, old_demo);
			if (is_old)
				belongs.owner = new_demo;
			return is_old;
		};
		std::vector<SavedCamera> changed;
		std::vector<CameraKey> old;
		for (auto camera : saved->All()) {
			const auto key = camera.Key();
			if (!moves(camera.belongs))
				continue;
			changed.push_back(std::move(camera));
			old.push_back(key);
		}
		if (!changed.empty() && !saved->Save(changed, old))
			return false;
		for (auto& camera : unused_cameras) {
			moves(camera.belongs);
			if (camera.saved_as)
				moves(camera.saved_as->belongs);
		}
		for (auto& key : removed_cameras)
			moves(key.belongs);
		return true;
	}

	void UpdateBelongs()
	{
		const auto demo = CurrentDemo(), map = Map();
		// While the next level of a demo loads.
		if (map.empty() && game->PlayingDemo())
			return;
		if (demo == last_demo && map == last_map) {
			if (const auto placed = demo.empty() ? nullptr : Selected())
				last_selected = placed->id;
			return;
		}
		for (auto& list : cameras)
			for (auto& camera : list.second.Take([&](const PlacedCamera& camera) {
				return camera.belongs.to != Belongs::To::MAP && (list.first != map || !camera.belongs.Fits(demo));
			}))
				PutAway(std::move(camera), list.first);
		if (!demo.empty() && demo != last_demo)
			LoadFor(demo);
		last_demo = demo;
		last_map = map;

		std::vector<PlacedCamera> rest;
		bool any = false;
		for (auto& camera : unused_cameras) {
			camera.away = !SameName(camera.map, map);
			if (!camera.belongs.Fits(demo) || map.empty() || (camera.away && !camera.Travels())) {
				rest.push_back(std::move(camera));
				continue;
			}
			camera.place = camera.own;
			cameras[map].Insert(camera);
			any = true;
		}
		unused_cameras = std::move(rest);
		if (any)
			SelectBest(cameras[map]);
	}
}
