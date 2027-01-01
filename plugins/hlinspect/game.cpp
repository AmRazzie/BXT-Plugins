// From HLInspect, licensed under the GNU GPL version 3. See LICENSE.txt.

#include "game.hpp"

#include <algorithm>
#include <cstring>

#include "HLSDK/common/triangleapi.h"
#include "names.hpp"

namespace hli::game
{
	namespace
	{
		constexpr int NODE_LIMIT = 4096, LINK_LIMIT = 65536, ROUTE_SIZE = 8, WAYPOINT_IS_GOAL = 128, SOUND_COUNT = 64, SOUND_SIZE = 0x20;
		constexpr int MIND_SIZE = 0x210;
		// Counted from the monster's m_MonsterState. This is the same in all games that didn't change the monster code much, only the
		// place of m_MonsterState differs.
		constexpr int SCHEDULE = 0xc, SCHEDULE_INDEX = 0x10;

		struct Layout
		{
			const char* pattern;
			std::string name;
			// 0 is for the normal place.
			int state, cine, audible, radius, interruptible, node_size;
			int schedule_at; // Where the pattern has the offset of m_pSchedule.
			int route = -1, route_index = 0;
		};

		// CBaseMonster::ChangeSchedule, which has the offset of m_pSchedule in it. The last one is for Half-Life and mods based on it.
		const Layout CHANGE_SCHEDULE[] = {
			{ "8B 44 24 04 33 D2 89 81 74 01 00 00 89 91 78 01 00 00 89 91 70 01 00 00 89 91 7C 01 00 00 89 91 88 02 00 00",
				"Condition Zero Deleted Scenes", 0x168, 0x148, 0xd4, 0x34c, 0, 0x60, 0 },
			{ "8B 44 24 04 53 57 8B F9 33 DB 89 87 4C 01 00 00 89 9F 50 01 00 00 89 9F 48 01 00 00 89 9F BC 00 00 00",
				"Gunman Chronicles", 0x140, 0, 0, 0x284, 0x2a4, 0, 0 },
			{ "8B 81 84 01 00 00 33 D2 3B C2 56 74 55 8B 00 3B C2 74 4F 8B B1 88 01 00 00 57 8B 3C F0",
				"Opposing Force", 0x178, 0, 0, 0x2d8, 0, 0, 0 },
			{ "8B 81 48 01 00 00 33 D2 3B C2 56 74 55 8B 00 3B C2 74 4F 8B B1 4C 01 00 00 57 8B 3C F0",
				"Opposing Force (WON)", 0x13c, 0, 0, 0x29c, 0, 0, 0 },
			{ "8B 44 24 04 33 D2 89 81 ?? ?? 00 00 89 91 ?? ?? 00 00 89 91 ?? ?? 00 00 89 91 ?? ?? 00 00 89 91 ?? ?? 00 00",
				"Half-Life", 0, 0, 0, 0, 0, 0, 8 },
		};

		// CBasePlayer::ForceClientDllUpdate in the versions where m_flRadius is somewhere else.
		const struct { const char* pattern; int radius; } FORCE_UPDATE[] = {
			{ "83 C8 FF C7 81 70 04 00 00 01 00 00 00 89 81 9C 04 00 00 89 81 A0 04 00 00 8B 81 78 04 00 00", 0x2ac },
			{ "83 C8 FF 89 81 D0 04 00 00 89 81 D4 04 00 00 8B 81 AC 04 00 00 0C C0 89 81 AC 04 00 00", 0x2dc },
			{ "8B D1 83 C9 FF 57 8B 82 CC 05 00 00 89 8A 64 06 00 00 0C C0 89 8A 68 06 00 00", 0x350 },
		};

		// CBaseMonster::RouteNew followed by FRouteClear.
		const char* const ROUTE_NEW[] = {
			"33 C0 89 81 ?? ?? ?? ?? 89 81 ?? ?? ?? ?? C3 90 8B 81 ?? ?? ?? ?? C1 E0 04",
			"33 C0 89 81 ?? ?? ?? ?? 89 81 ?? ?? ?? ?? C3 90 8B 81 ?? ?? ?? ?? 83 C0 14",
			"33 C0 89 81 ?? ?? ?? ?? 89 81 ?? ?? ?? ?? C3 90 8B 81 ?? ?? ?? ?? 83 C0 16",
		};

		// CSoundEnt::ActiveList. The last number is the offset of m_iActiveSound.
		const char* const ACTIVE_LIST[] = {
			"A1 ?? ?? ?? ?? 85 C0 75 04 83 C8 FF C3 8B 40 58 C3",
			"A1 ?? ?? ?? ?? 85 C0 75 04 83 C8 FF C3 8B 40 24 C3",
			"A1 ?? ?? ?? ?? 85 C0 75 04 83 C8 FF C3 8B 40 64 C3",
			"A1 ?? ?? ?? ?? 85 C0 75 04 83 C8 FF C3 8B 40 50 C3",
		};

		// How variables are saved, for the lists of these in the game.
		constexpr int FIELD_EHANDLE_KIND = 4, FIELD_INTEGER_KIND = 10;

		template<typename T>
		std::optional<T> Read(std::uintptr_t address)
		{
			T value;
			if (!address || !api->read_memory(plugin, reinterpret_cast<const void*>(address), &value, sizeof(value)))
				return std::nullopt;
			return value;
		}

		std::vector<unsigned char> ReadBytes(std::uintptr_t address, size_t size)
		{
			std::vector<unsigned char> data(size);
			if (!address || !api->read_memory(plugin, reinterpret_cast<const void*>(address), data.data(), size))
				data.clear();
			return data;
		}

		template<typename T>
		T At(const std::vector<unsigned char>& data, size_t offset)
		{
			T value = {};
			if (offset + sizeof(T) <= data.size())
				std::memcpy(&value, data.data() + offset, sizeof(T));
			return value;
		}

		std::string ReadString(std::uintptr_t address)
		{
			constexpr size_t LONGEST = 128;
			std::string text;
			while (text.size() < LONGEST) {
				const auto letter = Read<char>(address + text.size());
				if (!letter || !*letter)
					break;
				text += *letter;
			}
			return text;
		}

		std::uintptr_t FindCode(const char* pattern)
		{
			return reinterpret_cast<std::uintptr_t>(api->find_pattern(plugin, "server", pattern));
		}

		std::string Hex(const void* data, size_t size)
		{
			std::string text;
			for (size_t i = 0; i < size; ++i) {
				char byte[4];
				std::snprintf(byte, sizeof(byte), "%02X ", static_cast<const unsigned char*>(data)[i]);
				text += byte;
			}
			return text;
		}

		// The game has a list of what it saves of every class, with the names and places of the variables. This returns the place of
		// the first variable with this name, or nothing.
		std::optional<int> SavedField(const char* name, int kind)
		{
			std::string bytes = std::string(1, '\0') + name;
			const auto text = FindCode(Hex(bytes.c_str(), bytes.size() + 1).c_str());
			if (!text)
				return std::nullopt;
			// TYPEDESCRIPTION: kind, name, offset.
			const std::uint32_t entry[] = { static_cast<std::uint32_t>(kind), static_cast<std::uint32_t>(text + 1) };
			const auto field = FindCode(Hex(entry, sizeof(entry)).c_str());
			const auto offset = field ? Read<int>(field + 8) : std::nullopt;
			return offset && *offset >= 0 && *offset < 0x2000 ? offset : std::nullopt;
		}

		std::optional<Layout> FindLayout()
		{
			for (const auto& version : CHANGE_SCHEDULE) {
				const auto address = FindCode(version.pattern);
				if (!address)
					continue;
				auto layout = version;
				if (layout.schedule_at) {
					const auto data = ReadBytes(address + layout.schedule_at, 16);
					const auto schedule = At<int>(data, 0);
					if (data.empty() || At<int>(data, 6) != schedule + 4 || At<int>(data, 12) != schedule - 4)
						continue;
					layout.state = schedule - SCHEDULE;
					layout.radius = layout.state + 0x13c;
				}
				if (!layout.cine)
					layout.cine = 0x124;
				if (!layout.audible)
					layout.audible = 0xb0;
				if (!layout.node_size)
					layout.node_size = 0x58;
				for (const auto& update : FORCE_UPDATE)
					if (FindCode(update.pattern)) {
						layout.radius = update.radius;
						layout.interruptible = 0;
						break;
					}
				if (!layout.interruptible)
					layout.interruptible = layout.radius + 0x1c;

				for (const auto pattern : ROUTE_NEW) {
					const auto route = FindCode(pattern);
					const auto data = route ? ReadBytes(route, 16) : std::vector<unsigned char>();
					if (data.empty())
						continue;
					// Both must be inside of the part of the monster that's read.
					const int first = At<int>(data, 4) - 0xc - layout.state, index = At<int>(data, 10) - layout.state;
					if (first >= 0 && first < 0x180 && index >= 0 && index < 0x200) {
						layout.route = first;
						layout.route_index = index;
						break;
					}
				}
				return layout;
			}
			return std::nullopt;
		}

		struct SoundLayout
		{
			std::uint32_t pointer;
			int active, pool;
		};

		std::optional<SoundLayout> FindSounds()
		{
			for (const auto pattern : ACTIVE_LIST)
				if (const auto address = FindCode(pattern)) {
					const auto data = ReadBytes(address, 17);
					const int active = At<unsigned char>(data, 15);
					// m_iActiveSound is followed by m_cLastActiveSounds and m_fShowReport, and then by the sounds.
					if (!data.empty())
						return SoundLayout{ At<std::uint32_t>(data, 1), active, active + 12 };
				}
			return std::nullopt;
		}

		// Finding takes a while, so it's done once for every loaded server library.
		void* library = nullptr;
		size_t library_size = 0;
		std::optional<Layout> layout;
		std::optional<SoundLayout> sounds;
		std::optional<int> squad, irritation;

		void Update()
		{
			size_t size = 0;
			const auto base = api->module(plugin, "server", &size);
			if (base == library && size == library_size)
				return;
			library = base;
			library_size = size;
			layout.reset();
			sounds.reset();
			squad.reset();
			irritation.reset();
			if (!base)
				return;
			layout = FindLayout();
			sounds = FindSounds();
			squad = SavedField("m_hSquadLeader", FIELD_EHANDLE_KIND);
			irritation = SavedField("m_irritation", FIELD_INTEGER_KIND);
			if (!layout)
				Print("hlinspect: this version of the game isn't supported, so monsters and scripts have no details.");
			else if (layout->route < 0)
				Print("hlinspect: couldn't find the monster routes in this version of the game.");
			if (!sounds)
				Print("hlinspect: couldn't find the sounds in this version of the game.");
		}

		globalvars_t* Globals()
		{
			return static_cast<globalvars_t*>(api->get_interface(plugin, "globals"));
		}

		edict_t* Edicts()
		{
			return static_cast<edict_t*>(api->get_interface(plugin, "edicts"));
		}

		bool Exists(const edict_t& edict)
		{
			return !edict.free && edict.pvPrivateData;
		}

		std::uintptr_t ClassOf(const edict_t& entity)
		{
			return reinterpret_cast<std::uintptr_t>(entity.pvPrivateData);
		}

		float TraceNode(const hull_t& hull, int node, float start, float end, const Vec3& from, const Vec3& way, int depth)
		{
			if (node < 0)
				return node == CONTENTS_SOLID || node == CONTENTS_SKY ? start : 1;
			if (node < hull.firstclipnode || node > hull.lastclipnode || depth > 4096)
				return 1;
			const auto& split = hull.clipnodes[node];
			const auto& plane = hull.planes[split.planenum];
			const float distance = from.x * plane.normal[0] + from.y * plane.normal[1] + from.z * plane.normal[2] - plane.dist;
			const float change = way.x * plane.normal[0] + way.y * plane.normal[1] + way.z * plane.normal[2];
			const float at_start = distance + change * start, at_end = distance + change * end;
			const int side = at_start < 0;
			if ((at_end < 0) == (side == 1))
				return TraceNode(hull, split.children[side], start, end, from, way, depth + 1);
			const float middle = std::min(std::max(-distance / change, start), end);
			const float first = TraceNode(hull, split.children[side], start, middle, from, way, depth + 1);
			return first < 1 ? first : TraceNode(hull, split.children[!side], middle, end, from, way, depth + 1);
		}

		std::vector<unsigned char> ReadSounds()
		{
			Update();
			const auto address = sounds ? Read<std::uint32_t>(sounds->pointer) : std::nullopt;
			if (!address || !*address)
				return {};
			return ReadBytes(*address + sounds->active, sounds->pool - sounds->active + SOUND_COUNT * SOUND_SIZE);
		}

		Graph graph;
		std::vector<unsigned char> graph_header;
		int level = 0;
	}

	int Entity::Level()
	{
		return game::level;
	}

	edict_t* Entity::Get() const
	{
		const auto edicts = Edicts();
		const auto globals = Globals();
		if (!edicts || !globals || level != Level() || index < 0 || index >= globals->maxEntities)
			return nullptr;
		auto& edict = edicts[index];
		return Exists(edict) && edict.serialnumber == serial ? &edict : nullptr;
	}

	bool ServerActive()
	{
		return Edicts() && Globals();
	}

	edict_t* Player()
	{
		return static_cast<edict_t*>(api->get_interface(plugin, "player"));
	}

	Entity Of(const edict_t* edict)
	{
		return { static_cast<int>(edict - Edicts()), edict->serialnumber };
	}

	float Time()
	{
		const auto globals = Globals();
		return globals ? globals->time : GameTime();
	}

	std::string String(string_t text)
	{
		const auto globals = Globals();
		return text && globals && globals->pStringBase ? globals->pStringBase + text : "";
	}

	std::vector<Entity> Find(const std::string& classname)
	{
		std::vector<Entity> found;
		const auto edicts = Edicts();
		const auto globals = Globals();
		if (!edicts || !globals)
			return found;
		const bool prefix = !classname.empty() && classname.back() == '*';
		const auto length = classname.size() - prefix;
		for (int i = 0; i < globals->maxEntities; ++i) {
			const auto& edict = edicts[i];
			if (!Exists(edict) || !edict.v.classname)
				continue;
			const auto name = globals->pStringBase + edict.v.classname;
			if (prefix ? !std::strncmp(name, classname.c_str(), length) : classname == name)
				found.push_back({ i, edict.serialnumber });
		}
		return found;
	}

	std::optional<Entity> FromClass(std::uint32_t address)
	{
		const auto edicts = Edicts();
		const auto globals = Globals();
		for (int i = 0; address && edicts && globals && i < globals->maxEntities; ++i)
			if (Exists(edicts[i]) && ClassOf(edicts[i]) == address)
				return Entity{ i, edicts[i].serialnumber };
		return std::nullopt;
	}

	std::optional<Entity> Aimed()
	{
		const auto functions = static_cast<enginefuncs_t*>(api->get_interface(plugin, "enginefuncs"));
		const auto player = Player();
		if (!functions || !player)
			return std::nullopt;
		bxt_player now;
		api->player(plugin, &now);
		constexpr float FAR_AWAY = 8192;
		constexpr float RADIANS = 3.14159265f / 180;
		const float pitch = now.viewangles[0] * RADIANS, yaw = now.viewangles[1] * RADIANS;
		const auto eyes = Vector3(player->v.origin) + Vector3(player->v.view_ofs);
		const float from[] = { eyes.x, eyes.y, eyes.z };
		const float to[] = { eyes.x + std::cos(pitch) * std::cos(yaw) * FAR_AWAY, eyes.y + std::cos(pitch) * std::sin(yaw) * FAR_AWAY,
			eyes.z - std::sin(pitch) * FAR_AWAY };
		TraceResult trace = {};
		functions->pfnTraceLine(from, to, 0, player, &trace);
		if (!trace.pHit || !Exists(*trace.pHit) || String(trace.pHit->v.classname).compare(0, 8, "monster_"))
			return std::nullopt;
		return Of(trace.pHit);
	}

	bool InPvs(const edict_t& entity)
	{
		const auto client = Client();
		if (!client || !client->pTriAPI)
			return false;
		const auto eyes = Vector3(entity.v.origin) + Vector3(entity.v.view_ofs);
		float point[] = { eyes.x, eyes.y, eyes.z };
		return client->pTriAPI->BoxInPVS(point, point) != 0;
	}

	float Trace(const Vec3& from, const Vec3& to)
	{
		const auto client = Client();
		const auto world = client ? client->GetEntityByIndex(0) : nullptr;
		if (!world || !world->model)
			return 1;
		const auto& hull = world->model->hulls[0];
		if (!hull.clipnodes || !hull.planes)
			return 1;
		const float free = TraceNode(hull, hull.firstclipnode, 0, 1, from, to - from, 0);
		// If it starts in a wall, there's nothing better.
		return free > 0 ? free : 1;
	}

	bool ToScreen(const Vec3& point, int& x, int& y)
	{
		const float place[] = { point.x, point.y, point.z };
		return api->world_to_screen(plugin, place, &x, &y) != 0;
	}

	std::optional<Mind> Think(const edict_t& entity)
	{
		Update();
		if (!layout)
			return std::nullopt;
		Mind mind;
		mind.data = ReadBytes(ClassOf(entity) + layout->state, MIND_SIZE);
		if (mind.data.empty())
			return std::nullopt;
		mind.state = At<int>(mind.data, 0);
		mind.cine = At<std::uint32_t>(mind.data, layout->cine);
		mind.audible = At<int>(mind.data, layout->audible);
		return mind;
	}

	std::optional<Schedule> ScheduleOf(const Mind& mind)
	{
		struct Saved // Schedule_t
		{
			std::uint32_t tasks;
			int count, interrupts, sounds;
			std::uint32_t name;
		};
		struct Task
		{
			int number;
			float data;
		};
		const auto schedule = Read<Saved>(At<std::uint32_t>(mind.data, SCHEDULE));
		if (!schedule)
			return std::nullopt;
		Schedule now;
		now.name = ReadString(schedule->name);
		if (now.name.empty())
			now.name = "?";
		const int index = At<int>(mind.data, SCHEDULE_INDEX);
		if (index < 0 || index >= schedule->count)
			return now;
		if (const auto task = Read<Task>(schedule->tasks + index * sizeof(Task))) {
			now.task = task->number;
			now.data = task->data;
		}
		return now;
	}

	std::vector<Vec3> Route(const Mind& mind, const Vec3& origin)
	{
		if (!layout || layout->route < 0)
			return {};
		const int index = At<int>(mind.data, layout->route_index);
		if (index < 0)
			return {};
		std::vector<Vec3> points = { origin };
		for (int i = index; i < ROUTE_SIZE; ++i) {
			const int waypoint = layout->route + i * 0x10;
			const int kind = At<int>(mind.data, waypoint + 12);
			if (!kind)
				break;
			points.push_back(At<Vec3>(mind.data, waypoint));
			if (kind & WAYPOINT_IS_GOAL)
				break;
		}
		if (points.size() < 2)
			points.clear();
		return points;
	}

	std::optional<Script> ScriptAt(std::uint32_t address)
	{
		Update();
		if (!layout || !address)
			return std::nullopt;
		const auto interruptible = Read<int>(address + layout->interruptible);
		const auto radius = Read<float>(address + layout->radius);
		if (!interruptible || !radius)
			return std::nullopt;
		return Script{ *interruptible != 0, *radius };
	}

	std::optional<Entity> Leader(const edict_t& entity)
	{
		Update();
		int further;
		if (!squad || !CanBeInSquad(String(entity.v.classname), further))
			return std::nullopt;
		// EHANDLE: edict_t and its serial number, which changes when another entity takes the place.
		struct Handle
		{
			std::uint32_t edict;
			int serial;
		};
		const auto handle = Read<Handle>(ClassOf(entity) + *squad + further);
		if (!handle || !handle->edict)
			return std::nullopt;
		// The number can be anything if the place is wrong, so it's compared with all real ones.
		const auto edicts = Edicts();
		const auto globals = Globals();
		for (int i = 0; edicts && globals && i < globals->maxEntities; ++i)
			if (reinterpret_cast<std::uintptr_t>(edicts + i) == handle->edict)
				return Exists(edicts[i]) && edicts[i].serialnumber == handle->serial && CanBeInSquad(String(edicts[i].v.classname), further)
					? std::optional<Entity>(Entity{ i, handle->serial }) : std::nullopt;
		return std::nullopt;
	}

	std::optional<Nihilanth> ReadNihilanth(const edict_t& entity)
	{
		Update();
		if (!irritation || String(entity.v.classname) != "monster_nihilanth")
			return std::nullopt;
		// m_irritation, m_iLevel, m_iTeleport, m_hRecharger, m_hSphere[20], m_iActiveSpheres.
		const auto data = ReadBytes(ClassOf(entity) + *irritation, 0xb8);
		if (data.empty())
			return std::nullopt;
		return Nihilanth{ At<int>(data, 0), At<int>(data, 4), At<int>(data, 0xb4) };
	}

	std::vector<Sound> Sounds()
	{
		std::vector<Sound> list;
		const auto data = ReadSounds();
		if (data.empty())
			return list;
		int index = At<int>(data, 0);
		while (index >= 0 && index < SOUND_COUNT && list.size() < SOUND_COUNT) {
			const size_t at = 12 + index * SOUND_SIZE;
			list.push_back({ At<Vec3>(data, at), At<int>(data, at + 0xc), At<int>(data, at + 0x10) });
			index = At<int>(data, at + 0x18);
		}
		return list;
	}

	std::vector<Vec3> SoundPlaces()
	{
		std::vector<Vec3> places;
		const auto data = ReadSounds();
		for (int i = 0; i < SOUND_COUNT && !data.empty(); ++i)
			places.push_back(At<Vec3>(data, 12 + i * SOUND_SIZE));
		return places;
	}

	std::vector<Vec3> Links(const std::vector<Vec3>& nodes, const std::vector<std::uint16_t>& pairs)
	{
		std::vector<Vec3> links;
		links.reserve(pairs.size());
		for (size_t i = 0; i + 1 < pairs.size(); i += 2)
			if (pairs[i] < nodes.size() && pairs[i + 1] < nodes.size()) {
				links.push_back(nodes[pairs[i]]);
				links.push_back(nodes[pairs[i + 1]]);
			}
		return links;
	}

	void NewLevel()
	{
		++level;
		// The same graph can come back, but with new entities.
		graph_header.clear();
	}

	// Reading it takes a while, so it's only done after something in its header changes.
	const Graph& Nodes()
	{
		const auto header = ReadBytes(reinterpret_cast<std::uintptr_t>(api->get_interface(plugin, "world_graph")), 0x20);
		if (header == graph_header && (!header.empty() || graph.nodes.empty()))
			return graph;
		graph_header = header;
		const int version = graph.version + 1;
		graph = {};
		graph.version = version;

		const int node_count = At<int>(header, 0x18), link_count = At<int>(header, 0x1c);
		if (node_count <= 0 || node_count > NODE_LIMIT)
			return graph;
		Update();
		const int node_size = layout ? layout->node_size : 0x58;
		const auto nodes = ReadBytes(At<std::uint32_t>(header, 0xc), node_count * node_size);
		if (nodes.empty())
			return graph;
		for (int i = 0; i < node_count; ++i)
			graph.nodes.push_back(At<Vec3>(nodes, i * node_size));

		constexpr int LINK_SIZE = 0x18;
		if (link_count <= 0 || link_count > LINK_LIMIT)
			return graph;
		const auto links = ReadBytes(At<std::uint32_t>(header, 0x10), link_count * LINK_SIZE);
		std::vector<std::uint32_t> known;
		for (int i = 0; i < link_count && !links.empty(); ++i) {
			const int from = At<int>(links, i * LINK_SIZE), to = At<int>(links, i * LINK_SIZE + 4);
			if (from >= 0 && from < node_count && to >= 0 && to < node_count) {
				graph.pairs.push_back(static_cast<std::uint16_t>(from));
				graph.pairs.push_back(static_cast<std::uint16_t>(to));
			}
			// Something in the way, as its entvars_t.
			const auto blocker = At<std::uint32_t>(links, i * LINK_SIZE + 8);
			if (!blocker || std::find(known.begin(), known.end(), blocker) != known.end())
				continue;
			known.push_back(blocker);
			const auto edicts = Edicts();
			const auto globals = Globals();
			for (int e = 0; edicts && globals && e < globals->maxEntities; ++e)
				if (Exists(edicts[e]) && reinterpret_cast<std::uintptr_t>(&edicts[e].v) == blocker)
					graph.blockers.push_back({ e, edicts[e].serialnumber });
		}
		graph.links = Links(graph.nodes, graph.pairs);
		return graph;
	}

	Description Describe()
	{
		Update();
		const auto at = [](const std::string& name, int offset) {
			char text[32];
			std::snprintf(text, sizeof(text), " at 0x%x", offset);
			return name + text;
		};
		return {
			layout ? at(layout->name + ", m_MonsterState", layout->state) : "not found",
			layout && layout->route >= 0 ? "found" : "not found",
			sounds ? "found" : "not found",
			api->get_interface(plugin, "world_graph") ? "found" : "not found, load a map first",
			squad ? at("m_hSquadLeader", *squad) : "not found",
			irritation ? at("m_irritation", *irritation) : "not found",
		};
	}
}
