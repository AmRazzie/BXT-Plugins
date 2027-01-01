// Plays the plugin hlinspect in a small game that is only in the memory of this program.
//
// With HLI_IMAGE, it uses a real server library instead of the made up one: a file with its memory at 0x10000000, only on Linux.
// HLI_OFFSETS are the places of m_hSquadLeader, m_irritation, m_MonsterState and m_iActiveSound in it. HLI_PICTURES is a folder
// for pictures of the menu.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <sys/mman.h>
#endif

#include <bxt_plugin.h>
#include <hlsdk.hpp>
#include "HLSDK/common/triangleapi.h"
#include "HLSDK/public/keydefs.h"

#include "draw.hpp"
#include "filter.hpp"
#include "menu.hpp"
#include "pages.hpp"
#include "smooth.hpp"

#ifdef _WIN32
#define GL_CALL __stdcall
#else
#define GL_CALL
#endif

extern "C" int BXT_CALL bxt_plugin_main(const bxt_api* api, bxt_plugin* plugin);

namespace
{
	int failures = 0;
	std::vector<std::string> prints;

	void Check(bool good, const std::string& what)
	{
		if (good)
			return;
		++failures;
		std::cout << "FAILED: " << what << '\n';
	}

	// What was drawn since the last frame.
	struct DrawnText
	{
		int x, y;
		std::string text;
		bool menu; // After the menu started.
	};
	std::vector<DrawnText> texts;
	std::ostringstream picture;
	std::vector<std::pair<bxt_primitive, std::vector<hli::Vec3>>> vertices;
	int rectangles = 0;
	int width = 1280, height = 720;

	std::string Escape(const std::string& text)
	{
		std::string out;
		for (const char letter : text)
			out += letter == '<' ? "&lt;" : letter == '&' ? "&amp;" : std::string(1, letter);
		return out;
	}
}

namespace hli
{
	void FillRectangle(const Area& area, const Color& color)
	{
		++rectangles;
		picture << "<rect x='" << area.x << "' y='" << area.y << "' width='" << std::max(area.width, 0) << "' height='" << std::max(area.height, 0) << "' fill='rgb("
			<< int(color.r * 255) << ',' << int(color.g * 255) << ',' << int(color.b * 255) << ")' fill-opacity='" << color.a << "'/>\n";
	}
}

namespace
{
	float modelview[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	int scissor[4] = {}; // Off without a width.
}

extern "C"
{
	void GL_CALL glGetFloatv(unsigned, float* out) { std::copy(modelview, modelview + 16, out); }
	unsigned char GL_CALL glIsEnabled(unsigned) { return scissor[2] > 0; }
	void GL_CALL glGetIntegerv(unsigned name, int* out)
	{
		constexpr unsigned VIEWPORT = 0x0BA2;
		const int viewport[] = { 0, 0, width, height };
		std::copy(name == VIEWPORT ? viewport : scissor, (name == VIEWPORT ? viewport : scissor) + 4, out);
	}
}

namespace
{
	// The game.

	bool playing = false, recording = false, console = false, engine_menu = false, hidden = false, keys_off = false;
	float game_time = 10;
	std::string level = "maps/c1a3.bsp";
	std::map<std::string, std::string> binds; // Command to key.
	std::vector<std::string> demo;
	const std::string* demo_message = nullptr;
	std::vector<int> game_keys; // Keys that got to the game.
	float angles[3] = {};
	float mouse_right = 0, mouse_down = 0;
	bool has_wall = false;

	constexpr int EDICTS = 256;
	edict_t edicts[EDICTS];
	globalvars_t globals;
	std::string strings(1, '\0');
	std::deque<std::array<unsigned char, 0x800>> classes;
	std::array<unsigned char, 0x1000> sound_list;

	unsigned char made_up[0x4000];
	unsigned char* image = made_up;
	size_t image_size = sizeof(made_up);
	int leader_at = 0x260, irritation_at = 0x2cc, state_at = 0x138, active_at = 0x24;

	template<typename T>
	void Put(unsigned char* where, T value)
	{
		std::memcpy(where, &value, sizeof(value));
	}

	std::vector<int> ParsePattern(const std::string& pattern)
	{
		std::vector<int> bytes;
		std::istringstream stream(pattern);
		for (std::string byte; stream >> byte;)
			bytes.push_back(byte == "??" ? -1 : std::stoi(byte, nullptr, 16));
		return bytes;
	}

	unsigned char* PutPattern(unsigned char* where, const std::string& pattern)
	{
		for (const int byte : ParsePattern(pattern))
			*where++ = static_cast<unsigned char>(byte < 0 ? 0 : byte);
		return where;
	}

	void MakeImage()
	{
		// CBaseMonster::ChangeSchedule.
		auto code = made_up + 0x100;
		PutPattern(code, "8B 44 24 04 33 D2 89 81 ?? ?? 00 00 89 91 ?? ?? 00 00 89 91 ?? ?? 00 00 89 91 ?? ?? 00 00 89 91 ?? ?? 00 00");
		const int schedule = state_at + 0xc;
		Put(code + 8, schedule);
		Put(code + 14, schedule + 4);
		Put(code + 20, schedule - 4);
		// RouteNew.
		code = made_up + 0x200;
		PutPattern(code, "33 C0 89 81 ?? ?? ?? ?? 89 81 ?? ?? ?? ?? C3 90 8B 81 ?? ?? ?? ?? C1 E0 04");
		Put(code + 4, state_at + 0x20 + 0xc);
		Put(code + 10, state_at + 0xa8);
		// ActiveList.
		code = made_up + 0x300;
		PutPattern(code, "A1 ?? ?? ?? ?? 85 C0 75 04 83 C8 FF C3 8B 40 24 C3");
		Put(code + 1, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(made_up + 0x3000)));
		// The save tables.
		std::strcpy(reinterpret_cast<char*>(made_up + 0x401), "m_hSquadLeader");
		std::strcpy(reinterpret_cast<char*>(made_up + 0x421), "m_irritation");
		const auto field = [](unsigned char* where, int kind, unsigned char* name, int offset) {
			Put(where, kind);
			Put(where + 4, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(name)));
			Put(where + 8, offset);
		};
		field(made_up + 0x500, 4, made_up + 0x401, leader_at);
		field(made_up + 0x520, 10, made_up + 0x421, irritation_at);
	}

	bool UseRealImage()
	{
#ifndef _WIN32
		const auto path = std::getenv("HLI_IMAGE");
		if (!path)
			return false;
		std::ifstream file(path, std::ios::binary);
		const std::string data((std::istreambuf_iterator<char>(file)), {});
		image = static_cast<unsigned char*>(mmap(reinterpret_cast<void*>(0x10000000), data.size(), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0));
		Check(image == reinterpret_cast<void*>(0x10000000) && !data.empty(), "the image is in the memory");
		std::memcpy(image, data.data(), data.size());
		image_size = data.size();
		std::istringstream offsets(std::getenv("HLI_OFFSETS"));
		offsets >> std::hex >> leader_at >> irritation_at >> state_at >> active_at;
		return true;
#else
		return false;
#endif
	}

	string_t MakeString(const std::string& text)
	{
		if (text.empty())
			return 0;
		// The game's strings stay where they are, so there's enough room from the start.
		const auto at = strings.size();
		strings += text + '\0';
		return static_cast<string_t>(at);
	}

	edict_t& MakeMonster(int index, const char* classname, float x, int state, int flags, const char* targetname = "")
	{
		auto& edict = edicts[index];
		edict = {};
		classes.emplace_back();
		auto& data = classes.back();
		data.fill(0);
		edict.pvPrivateData = data.data();
		edict.serialnumber = 100 + index;
		edict.v.classname = MakeString(classname);
		edict.v.targetname = MakeString(targetname);
		edict.v.origin = Vector(x, 0, 0);
		edict.v.mins = Vector(-16, -16, 0);
		edict.v.maxs = Vector(16, 16, 72);
		edict.v.spawnflags = flags;
		edict.v.movetype = MOVETYPE_STEP;
		edict.v.animtime = 9;
		Put(data.data() + state_at, state);
		return edict;
	}

	unsigned char* ClassOf(edict_t& edict)
	{
		return static_cast<unsigned char*>(edict.pvPrivateData);
	}

	void Lead(edict_t& monster, edict_t& leader, int further = 0, int serial = 0)
	{
		Put(ClassOf(monster) + leader_at + further, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&leader)));
		Put(ClassOf(monster) + leader_at + further + 4, serial ? serial : leader.serialnumber);
	}

	// The functions of the plugin API.

	std::map<std::string, std::string> cvars;
	std::map<std::string, std::pair<bxt_command_fn, void*>> commands;
	std::map<bxt_event, std::vector<std::pair<bxt_event_fn, void*>>> events;
	void (__cdecl* key_event)(int, int);
	int (__cdecl* hud_key_event)(int, int, const char*);
	void (__cdecl* hud_vid_init)();
	void (__cdecl* hud_redraw)(float, int);
	void (__cdecl* create_move)(float, usercmd_t*, int);
	bool in_menu = false;

	void Fire(bxt_event event)
	{
		for (const auto& handler : events[event])
			handler.first(nullptr, "", handler.second);
	}

	void __cdecl EngineKeyEvent(int key, int down)
	{
		if (playing && down) {
			engine_menu = true;
			return;
		}
		if (key == K_ESCAPE) {
			engine_menu = engine_menu || down;
			return;
		}
		std::string binding;
		for (const auto& bind : binds)
			if (hli::SameName(bind.second, hli::KeyName(key)))
				binding = bind.first;
		if (console || !hud_key_event(down, key, binding.c_str()))
			return;
		if (down && commands.count(binding)) {
			const char* const args[] = { "" };
			commands[binding].first(nullptr, 0, args, commands[binding].second);
		}
	}

	int __cdecl GameKeyEvent(int down, int key, const char*)
	{
		if (down)
			game_keys.push_back(key);
		return 1;
	}

	void __cdecl GameHudRedraw(float, int)
	{
		Fire(BXT_EVENT_HUD);
		Fire(BXT_EVENT_LABELS);
	}

	// Like in the game: the mouse turns the player.
	void __cdecl GameCreateMove(float, usercmd_t*, int)
	{
		angles[1] -= 0.022f * 3 * std::exchange(mouse_right, 0.0f);
		angles[0] += 0.022f * 3 * std::exchange(mouse_down, 0.0f);
	}

	bool ToScreen(const float* point, int& x, int& y)
	{
		x = static_cast<int>(width / 2 + point[0]);
		y = static_cast<int>(height / 2 - point[2] + point[1] / 10);
		return true;
	}

	cl_enginefunc_t MakeClient()
	{
		static demo_api_t demo_api = {};
		demo_api.IsPlayingback = []() -> int { return playing; };
		demo_api.IsRecording = []() -> int { return recording; };
		static triangleapi_t triangles = {};
		triangles.BoxInPVS = [](float*, float*) -> int { return 1; };
		cl_enginefunc_t client = {};
		client.pDemoAPI = &demo_api;
		client.pTriAPI = &triangles;
		client.GetClientTime = [] { return game_time; };
		client.pfnGetLevelName = [] { return level.c_str(); };
		client.Con_IsVisible = []() -> int { return console; };
		client.Key_LookupBinding = [](const char* command) -> const char* {
			const auto found = binds.find(command);
			return found == binds.end() ? nullptr : found->second.c_str();
		};
		client.pfnDrawConsoleStringLen = [](const char* text, int* length, int* line) {
			*length = static_cast<int>(std::strlen(text)) * 7;
			*line = 14;
		};
		client.GetViewAngles = [](float* out) { std::copy(angles, angles + 3, out); };
		client.SetViewAngles = [](float* in) { std::copy(in, in + 3, angles); };
		client.pfnGetCvarFloat = [](char* name) { return !std::strcmp(name, "sensitivity") ? 3.0f : 0.022f; };
		client.pfnGetCvarPointer = [](const char*) -> cvar_t* { return nullptr; };
		client.GetWindowCenterX = client.GetWindowCenterY = []() -> int { return 100; };
		client.GetEntityByIndex = [](int) -> cl_entity_t* {
			// Everything with an x above 150 is behind a wall.
			static mplane_t plane = {};
			plane.normal[0] = 1;
			plane.dist = 150;
			static dclipnode_t node = {};
			node.children[0] = CONTENTS_SOLID;
			node.children[1] = CONTENTS_EMPTY;
			static model_t model = {};
			model.hulls[0].clipnodes = &node;
			model.hulls[0].planes = &plane;
			static cl_entity_t world = {};
			world.model = &model;
			return has_wall ? &world : nullptr;
		};
		return client;
	}

	bxt_api MakeApi()
	{
		bxt_api api = {};
		api.version = 9;
		api.print = [](bxt_plugin*, const char* text) { prints.push_back(text); };
		api.on = [](bxt_plugin*, bxt_event event, bxt_event_fn function, void* user) { events[event].push_back({ function, user }); };
		api.command = [](bxt_plugin*, const char* name, bxt_command_fn function, void* user) -> int { return commands.insert({ name, { function, user } }).second; };
		api.cvar = [](bxt_plugin*, const char* name, const char* value) { return reinterpret_cast<bxt_cvar*>(&*cvars.insert({ name, value }).first); };
		const static auto value = [](bxt_cvar* cvar) -> std::string& { return reinterpret_cast<std::pair<const std::string, std::string>*>(cvar)->second; };
		api.cvar_string = [](bxt_plugin*, bxt_cvar* cvar, char* out, size_t size) {
			const auto& text = value(cvar);
			const auto length = std::min(text.size(), size - 1);
			std::memcpy(out, text.data(), length);
			out[length] = 0;
			return text.size();
		};
		api.cvar_float = [](bxt_plugin*, bxt_cvar* cvar) { return static_cast<float>(std::atof(value(cvar).c_str())); };
		api.cvar_set = [](bxt_plugin*, bxt_cvar* cvar, const char* text) { value(cvar) = text; };
		api.player = [](bxt_plugin*, bxt_player* out) { *out = {}; };
		api.screen = [](bxt_plugin*, bxt_screen* out) { *out = { width, height, 14 }; };
		api.draw_text = [](bxt_plugin*, int x, int y, const char* text, const float* color) -> int {
			texts.push_back({ x, y, text, in_menu });
			const float white[] = { 1, 1, 1 };
			const auto rgb = color ? color : white;
			picture << "<text x='" << x << "' y='" << y + 11 << "' font-size='11.7' font-family='monospace' xml:space='preserve' fill='rgb(" << int(rgb[0] * 255) << ','
				<< int(rgb[1] * 255) << ',' << int(rgb[2] * 255) << ")'>" << Escape(text) << "</text>\n";
			return x + static_cast<int>(std::strlen(text)) * 7;
		};
		api.world_to_screen = [](bxt_plugin*, const float* point, int* x, int* y) -> int { return ToScreen(point, *x, *y); };
		api.draw_mode = [](bxt_plugin*, bxt_render_mode) {};
		api.draw_color = [](bxt_plugin*, const float*) {};
		api.draw_line_width = [](bxt_plugin*, float) {};
		api.draw_vertices = [](bxt_plugin*, bxt_primitive primitive, const float* points, size_t count) {
			const auto first = reinterpret_cast<const hli::Vec3*>(points);
			vertices.push_back({ primitive, std::vector<hli::Vec3>(first, first + count) });
		};
		api.get_interface = [](bxt_plugin*, const char* name) -> void* {
			static auto client = MakeClient();
			static enginefuncs_t server = {};
			server.pfnTraceLine = [](const float*, const float*, int, edict_t*, TraceResult* trace) { trace->pHit = &edicts[41]; };
			const std::string wanted = name;
			if (wanted == "cl_enginefuncs")
				return &client;
			if (playing)
				return nullptr;
			return wanted == "enginefuncs" ? static_cast<void*>(&server) : wanted == "globals" ? static_cast<void*>(&globals) : wanted == "edicts" ? edicts : wanted == "player" ? &edicts[1] : nullptr;
		};
		api.module = [](bxt_plugin*, const char*, size_t* size) -> void* {
			*size = image_size;
			return image;
		};
		api.symbol = [](bxt_plugin*, const char*, const char* name) -> void* {
			return !std::strcmp(name, "CL_CreateMove") ? reinterpret_cast<void*>(GameCreateMove) : nullptr;
		};
		api.find_pattern = [](bxt_plugin*, const char*, const char* pattern) -> void* {
			const auto bytes = ParsePattern(pattern);
			const auto found = std::search(image, image + image_size, bytes.begin(), bytes.end(), [](unsigned char a, int b) { return b < 0 || a == b; });
			return found == image + image_size ? nullptr : found;
		};
		api.read_memory = [](bxt_plugin*, const void* address, void* out, size_t size) -> int {
			if (reinterpret_cast<std::uintptr_t>(address) < 0x10000)
				return 0;
			std::memcpy(out, address, size);
			return 1;
		};
		api.hook = [](bxt_plugin*, void*, void* detour, void** original) -> int {
			create_move = reinterpret_cast<decltype(create_move)>(detour);
			*original = reinterpret_cast<void*>(GameCreateMove);
			return 1;
		};
		api.unhook = [](bxt_plugin*, void*) -> int { return 1; };
		api.build_number = [](bxt_plugin*) -> int { return 4554; };
		api.hook_bxt = [](bxt_plugin*, const char* name, void* detour, void** next) -> int {
			static void (__cdecl* const nothing)() = [] {};
			const std::string wanted = name;
			*next = reinterpret_cast<void*>(+nothing);
			if (wanted == "engine:Key_Event") {
				key_event = reinterpret_cast<decltype(key_event)>(detour);
				*next = reinterpret_cast<void*>(EngineKeyEvent);
			} else if (wanted == "client:HUD_Key_Event") {
				hud_key_event = reinterpret_cast<decltype(hud_key_event)>(detour);
				*next = reinterpret_cast<void*>(GameKeyEvent);
			} else if (wanted == "client:HUD_VidInit") {
				hud_vid_init = reinterpret_cast<decltype(hud_vid_init)>(detour);
			} else if (wanted == "client:HUD_Redraw") {
				hud_redraw = reinterpret_cast<decltype(hud_redraw)>(detour);
				*next = reinterpret_cast<void*>(GameHudRedraw);
			}
			return 1;
		};
		api.demo_write = [](bxt_plugin*, const void* data, size_t size) -> int {
			demo.emplace_back(static_cast<const char*>(data), size);
			return 1;
		};
		api.demo_read = [](bxt_plugin*, size_t* size) -> const void* {
			*size = demo_message->size();
			return demo_message->data();
		};
		api.hud_hidden = [](bxt_plugin*) -> int { return hidden; };
		api.keys_off = [](bxt_plugin*) -> int { return keys_off; };
		return api;
	}

	// The player.

	void Frame()
	{
		texts.clear();
		vertices.clear();
		picture.str("");
		game_time += 0.1f;
		usercmd_t cmd = {};
		if (!playing)
			create_move(0.01f, &cmd, 1);
		Fire(BXT_EVENT_WORLD);
		hud_redraw(game_time, 0);
		Fire(BXT_EVENT_FRAME);
	}

	const DrawnText* Find(const std::string& text)
	{
		// The menu is drawn last.
		for (auto it = texts.rbegin(); it != texts.rend(); ++it)
			if (it->text.find(text) != std::string::npos)
				return &*it;
		return nullptr;
	}

	void Has(const std::string& text)
	{
		Check(Find(text) != nullptr, "there's the text \"" + text + "\"");
	}

	void HasNot(const std::string& text)
	{
		Check(!Find(text), "there isn't the text \"" + text + "\"");
	}

	void Press(int key)
	{
		key_event(key, 1);
		key_event(key, 0);
	}

	void MoveTo(float x, float y)
	{
		float now_x, now_y;
		hli::menu.PointerPlace(now_x, now_y);
		// Through the mouse of the game.
		mouse_right = x - now_x;
		mouse_down = y - now_y;
		Frame();
		if (playing) {
			hli::menu.PointerPlace(now_x, now_y);
			hli::menu.MoveMouse(x - now_x, y - now_y);
			Frame();
		}
		hli::menu.PointerPlace(now_x, now_y);
		Check(std::abs(now_x - x) < 1.5f && std::abs(now_y - y) < 1.5f, "the mouse moves the pointer to " + std::to_string(x) + " " + std::to_string(y));
	}

	void Click(const std::string& text, int button = K_MOUSE1)
	{
		const auto found = Find(text);
		Check(found != nullptr, "there's \"" + text + "\" to click");
		if (!found)
			return;
		MoveTo(found->x + 3.0f, found->y + 5.0f);
		Press(button);
		Frame();
	}

	void Type(const std::string& text)
	{
		for (const char letter : text)
			Press(letter);
		Frame();
	}

	void Run(const std::string& name, std::vector<const char*> args = {})
	{
		prints.clear();
		args.push_back("");
		commands.at(name).first(nullptr, static_cast<int>(args.size()) - 1, args.data(), commands.at(name).second);
	}

	bool Printed(const std::string& text)
	{
		return std::any_of(prints.begin(), prints.end(), [&](const auto& line) { return line.find(text) != std::string::npos; });
	}

	void SavePicture(const std::string& name)
	{
		const auto folder = std::getenv("HLI_PICTURES");
		if (!folder)
			return;
		std::ofstream(std::string(folder) + "/" + name + ".svg") << "<svg xmlns='http://www.w3.org/2000/svg' width='" << width << "' height='" << height
			<< "'><rect width='100%' height='100%' fill='#456'/>" << picture.str() << "</svg>";
	}

	void PlayDemo(const std::vector<std::string>& messages)
	{
		playing = true;
		recording = false;
		Fire(BXT_EVENT_DEMO_PLAY);
		for (const auto& message : messages) {
			demo_message = &message;
			Fire(BXT_EVENT_DEMO_DATA);
		}
		Frame();
	}

	void StopDemo()
	{
		playing = false;
		Fire(BXT_EVENT_DEMO_STOP);
	}

	void MakeLevel()
	{
		strings.reserve(1 << 20);
		globals.maxEntities = EDICTS;
		globals.pStringBase = strings.data();
		classes.emplace_back();
		edicts[1].pvPrivateData = classes.back().data();
		edicts[1].v.classname = MakeString("player");

		auto& first = MakeMonster(41, "monster_human_grunt", -200, 2, 32 + 128 + 4);
		auto& second = MakeMonster(42, "monster_human_grunt", -100, 2, 0);
		auto& third = MakeMonster(43, "monster_human_grunt", 0, 3, 1);
		Lead(first, first);
		Lead(second, first);
		Lead(third, first, 0, 7); // From an older entity.
		auto& scientist = MakeMonster(57, "monster_scientist", 100, 1, static_cast<int>(256 + 0x80000000), "sci_door");
		Lead(scientist, first); // Something else is there in this class.
		auto& nihilanth = MakeMonster(60, "monster_nihilanth", 200, 2, 0);
		Put(ClassOf(nihilanth) + irritation_at, 2);
		Put(ClassOf(nihilanth) + irritation_at + 4, 3);
		Put(ClassOf(nihilanth) + irritation_at + 0xb4, 14);
		MakeMonster(61, "monster_barnacle", 240, 1, 0);
		MakeMonster(62, "monster_scientist_dead", 260, 8, 0);
		for (int i = 0; i < 30; ++i)
			MakeMonster(100 + i, "monster_headcrab", 300.0f + i, 1, 0);

		// What the first one does.
		static struct { std::uint32_t tasks; int count, interrupts, sounds; std::uint32_t name; } schedule;
		static struct { int number; float data; } tasks[2] = { { 2, 0 }, { 1, 1.5f } };
		static const char name[] = "Combat Stand";
		schedule = { static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(tasks)), 2, 0, 0, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(name)) };
		Put(ClassOf(first) + state_at + 0xc, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&schedule)));
		Put(ClassOf(first) + state_at + 0x10, 1);

		// One loud and one silent sound.
		sound_list.fill(0);
		const auto pattern = std::string("A1 ?? ?? ?? ?? 85 C0 75 04 83 C8 FF C3 8B 40 ") + std::array<const char*, 4>{ "24", "50", "58", "64" }[active_at == 0x24 ? 0 : active_at == 0x50 ? 1 : active_at == 0x58 ? 2 : 3] + " C3";
		const auto bytes = ParsePattern(pattern);
		const auto code = std::search(image, image + image_size, bytes.begin(), bytes.end(), [](unsigned char a, int b) { return b < 0 || a == b; });
		std::uint32_t pointer;
		std::memcpy(&pointer, code + 1, 4);
		Put(reinterpret_cast<unsigned char*>(static_cast<std::uintptr_t>(pointer)), static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(sound_list.data())));
		for (int i = 0; i < 2; ++i) {
			const auto sound = sound_list.data() + active_at + 12 + i * 32;
			Put(sound, 50.0f);
			Put(sound + 12, 1);
			Put(sound + 16, i == 0 ? 512 : 0);
			Put(sound + 24, i == 0 ? 1 : -1);
		}
	}

	size_t Points(bxt_primitive primitive)
	{
		size_t count = 0;
		for (const auto& drawn : vertices)
			if (drawn.first == primitive)
				count += drawn.second.size();
		return count;
	}

	// Tests.

	void TestFilters()
	{
		using hli::filter::Matches;
		Check(Matches("monster_human_*", "Monster_Human_Grunt"), "a star at the end");
		Check(Matches("*grunt", "monster_human_grunt") && !Matches("*grunt", "monster_human_grunt_ally"), "a star at the start");
		Check(Matches("a*b*c", "aXbXbc") && !Matches("a*b*c", "ab"), "several stars");
		Check(Matches("a.b", "a.b") && !Matches("a.b", "axb"), "a dot is only a dot");
		Check(!Matches("monster", "monster_barney"), "the whole name");
	}

	void TestSmooth()
	{
		using hli::smooth::Origin;
		hli::smooth::Forget();
		const hli::Vec3 a{ 0, 0, 0 }, b{ 10, 0, 0 };
		Origin(1, a, 1.0, 1.0);
		Origin(1, b, 1.1, 1.1);
		Check(std::abs(Origin(1, b, 1.1, 1.15).x - 5) < 0.01f, "in the middle of a move");
		Check(std::abs(Origin(1, b, 1.1, 1.25).x - 15) < 0.01f, "the model goes further");
		Check(Origin(1, { 500, 0, 0 }, 1.3, 1.3).x == 500, "a teleport");
		hli::smooth::Forget();
	}

	void TestTexts()
	{
		cvars["hli_npc_track_all"] = cvars["hli_npc_spawnflags"] = cvars["hli_squads"] = "1";
		Frame();
		Has("Squad leader");
		Has("Squad of 41");
		Has("4 Monster clip, 32 Squad leader, 128 Wait for script");
		Has("Level: 3, irritation: 2, spheres: 14");
		Has("2147483648 Fall to ground");
		Has("57: monster_scientist - sci_door");
		Has("Schedule: Combat Stand");
		Has("Task: Wait (1.5)");
		HasNot("monster_barnacle");
		HasNot("scientist_dead");
		Check(std::count_if(texts.begin(), texts.end(), [](const auto& text) { return text.text.rfind("Squad ", 0) == 0; }) == 2, "the wrong serial and the scientist aren't in the squad");
		Check(Points(BXT_LINES) == 2, "one line for the squad");
		cvars["hli_squads"] = "0";
		cvars["hli_sound_range"] = "1";
		Frame();
		float farthest = 0;
		for (const auto& drawn : vertices)
			for (const auto& point : drawn.second)
				farthest = std::max(farthest, point.y);
		Check(std::abs(farthest - 512) < 0.1f, "how far the sound is heard");
		Check(Points(BXT_LINES) == 32 * 3 * 2, "the silent sound has no circles");
		cvars["hli_sound_range"] = "0";
		cvars["hli_npc_dead"] = "2";
		cvars["hli_bbox"] = "1";
		cvars["hli_sounds"] = "1";
		Frame();
		Has("62: monster_scientist_dead");
		Has("Combat");
		Check(Points(BXT_LINES) == 37 * 24, "a box for every monster");
		cvars["hli_npc_dead"] = "1";
		cvars["hli_bbox"] = cvars["hli_sounds"] = "0";
		cvars["hli_hide"] = "1";
		Frame();
		Check(texts.empty() && vertices.empty(), "everything is hidden");
		cvars["hli_hide"] = "0";
	}

	void TestCommands()
	{
		Run("hli_status");
		Check(Printed("Monsters: ") && Printed("m_hSquadLeader at") && Printed("m_irritation at"), "the status");
		cvars["hli_npc_track_all"] = "0";
		Run("hli_npc_track_name", { "Big", "Bob" });
		Check(Printed("Tracking 41: Big Bob (monster_human_grunt)"), "tracking with a name");
		Run("hli_npc_rename", { "big bob (monster_human_grunt)", "Tim" });
		Check(Printed("is now Tim (monster_human_grunt)"), "renaming by the text");
		Run("hli_npc_rename", { "monster_human_grunt", "x" });
		Check(Printed("There are 2"), "several with the same text");
		Run("hli_npc_rename", { "42", "Tim" });
		Check(Printed("Tim (monster_human_grunt) #2"), "the same name twice");
		Run("hli_npc_track_list");
		Check(Printed("41: Tim (monster_human_grunt) #1") && Printed("only named"), "the list");

		// Loading a save makes new entities, with other numbers.
		std::swap(edicts[41], edicts[44]);
		edicts[44].serialnumber = 900;
		Fire(BXT_EVENT_MAP);
		Frame();
		Run("hli_npc_track_list");
		Check(Printed("44: Tim (monster_human_grunt) #1"), "the monster is found again after loading");
		std::swap(edicts[41], edicts[44]);
		edicts[41].serialnumber = 141;
		Fire(BXT_EVENT_MAP);
		Frame();
		Run("hli_npc_track_del");
		Run("hli_npc_track_list");
		Check(Printed("No monsters are tracked."), "everything is forgotten");

		Run("hli_npc_track_exclude", { "monster_head*" });
		Check(Printed("here now: 30"), "a new filter");
		Run("hli_npc_track_exclude_del", { "MONSTER_HEAD*" });
		Check(Printed("isn't left out anymore"), "no filter again");
		Check(cvars["hli_npc_track_excluded"] == hli::filter::DEFAULTS, "the other filters stay");
	}

	void TestMenu()
	{
		binds = { { "hli_menu", "F9" }, { "+forward", "w" }, { "+moveleft", "a" }, { "+use", "e" }, { "impulse 100", "f" } };
		Press(K_F9);
		Check(hli::menu.IsOpen(), "a bind opens the menu");
		Frame();
		Has("Monsters here: 37");
		Has("Hold ALT to use the mouse");
		// Without the pointer, everything is for the game.
		game_keys.clear();
		mouse_right = 100;
		for (const int key : std::vector<int>{ 'w', 't', K_MOUSE1, K_TAB })
			Press(key);
		Frame();
		Check(game_keys == std::vector<int>({ 'w', 't', K_MOUSE1, K_TAB }), "the player has the keys");
		Check(angles[1] != 0, "the player has the mouse");
		game_keys.clear();
		const float before = angles[1];

		key_event(K_ALT, 1);
		Frame();
		Click("41: monster_human_grunt");
		Has("Squad of 2");
		Has("Spawn flags: 164");
		Check(angles[1] == before, "the player doesn't turn with the pointer");
		Press('w');
		Check(game_keys == std::vector<int>({ 'w' }), "the player can always walk");
		SavePicture("monsters");
		Click("Always show its text");
		Has("on");
		Press('t');
		Frame();
		Check(!hli::pages::Selected()->tracked, "the key of a button");
		Click("Always show its text");
		Check(hli::pages::Selected()->tracked, "a setting is on");

		// Typing. Keys of the player also type then.
		Press('n');
		Type("bow");
		Press(K_BACKSPACE);
		Type("b");
		Has("bob_");
		Press(K_ENTER);
		Frame();
		Has("41: bob (monster_human_grunt)");
		Press('n');
		Type("x");
		Press(K_ESCAPE);
		Frame();
		Has("41: bob (monster_human_grunt)");
		Check(hli::menu.IsOpen(), "Esc only ends typing");

		// The wheel and the bar.
		const auto row = Find("100: monster_headcrab");
		HasNot("129: monster_headcrab");
		MoveTo(row ? row->x : Find("42: monster")->x, Find("42: monster")->y);
		for (int i = 0; i < 20; ++i)
			Press(K_MWHEELDOWN);
		Frame();
		Has("129: monster_headcrab");
		for (int i = 0; i < 20; ++i)
			Press(K_MWHEELUP);
		Frame();

		// The arrows select.
		Press(K_DOWNARROW);
		Frame();
		Check(hli::pages::Selected()->index == 42, "the arrows go to the next monster");

		// What a right click shows.
		Click("57: monster_scientist", K_MOUSE1 + 1);
		Has("Leave out monster_scientist");
		SavePicture("dropdown");
		Click("Leave out monster_scientist");
		Check(cvars["hli_npc_track_excluded"].find("|monster_scientist") != std::string::npos, "leaving out a type");
		Press('l');
		Frame();
		Check(cvars["hli_npc_track_excluded"] == hli::filter::DEFAULTS, "and not anymore");

		// Tabs and settings.
		Press(K_TAB);
		Frame();
		Has("Scripted sequences");
		SavePicture("show");
		Click("Dead monsters");
		Check(cvars["hli_npc_dead"] == "2", "the next value");
		Click("Dead monsters", K_MOUSE1 + 1);
		Click("Dead monsters", K_MOUSE1 + 1);
		Check(cvars["hli_npc_dead"] == "0", "the values before");
		Click("Dead monsters");
		Click("Filters");
		SavePicture("filters");
		Click("monster_barnacle");
		Check(cvars["hli_npc_track_excluded"].find("barnacle") == std::string::npos, "removing a filter");
		Click("Add a type or a name");
		Type("barney");
		Press(K_ENTER);
		Frame();
		Has("Left out: barney");
		Click("Remove all");
		Has("Nothing");
		Click("Add the ones from the start");
		Check(cvars["hli_npc_track_excluded"] == hli::filter::DEFAULTS, "the filters from the start");

		// The search.
		Press('i');
		Type("gon");
		Has("Show: Nodes for Gonarch");
		SavePicture("search");
		Press(K_ENTER);
		Frame();
		Has("Where Gonarch goes");
		Has("Node graph");
		Press(K_ENTER);
		Check(cvars["hli_bigmomma"] == "1", "Enter changes what the search found");
		cvars["hli_bigmomma"] = "0";
		Press('i');
		Type("sci_door");
		Click("Monsters: 57");
		Check(hli::pages::Selected() && hli::pages::Selected()->index == 57, "finding a monster");

		// The options.
		Press('o');
		Frame();
		Has("Transparency");
		SavePicture("options");
		const auto slider = Find("10%");
		MoveTo(slider->x + 5.0f, slider->y + 5.0f);
		key_event(K_MOUSE1, 1);
		MoveTo(slider ? Find("%")->x + 400.0f : 0, Find("Transparency")->y + 5.0f);
		key_event(K_MOUSE1, 0);
		Check(cvars["hli_menu_transparency"] == "100", "dragging a slider");
		cvars["hli_menu_transparency"] = "10";
		Frame();
		// The button at the bottom has the same name.
		const auto key_row = std::find_if(texts.begin(), texts.end(), [](const auto& text) { return text.text == "Always show text"; });
		MoveTo(key_row->x + 3.0f, key_row->y + 5.0f);
		Press(K_MOUSE1);
		Frame();
		Has("press a key");
		Press('n');
		Frame();
		Check(hli::menu.KeyOf(hli::Action::TRACK) == "N" && hli::menu.KeyOf(hli::Action::RENAME) == "T", "keys are swapped");
		for (int i = 0; i < 5; ++i)
			Press(K_MWHEELDOWN);
		Frame();
		Click("Reset the keybinds");
		Check(hli::menu.KeyOf(hli::Action::TRACK) == "T", "the keys from the start");

		// Moving it and its size.
		const auto title = Find("HLInspect");
		MoveTo(title->x + 2.0f, title->y + 5.0f);
		key_event(K_MOUSE1, 1);
		MoveTo(width - 2.0f, height - 2.0f);
		key_event(K_MOUSE1, 0);
		Frame();
		Check(cvars["hli_menu_position"] == "1.0000 1.0000", "the menu is in the corner, at " + cvars["hli_menu_position"]);
		Has("Close ESC");
		const auto corner = *Find("HLInspect");
		const float left = corner.x - 8.0f, top = corner.y - 3.0f;
		MoveTo(left + 1, top + 1);
		key_event(K_MOUSE1, 1);
		MoveTo(left + 41, top + 61);
		key_event(K_MOUSE1, 0);
		Frame();
		Check(Find("HLInspect")->y == corner.y + 60 && cvars["hli_menu_size"] != "", "the size of the menu");
		cvars["hli_menu_size"] = cvars["hli_menu_position"] = "";

		// A right click on a free place keeps the pointer.
		MoveTo(width - 5.0f, 5);
		Press(K_MOUSE1 + 1);
		key_event(K_ALT, 0);
		Frame();
		Press('o');
		Frame();
		Check(hli::menu.Tab() == 0, "the keys still work without holding the key");
		Press(K_ESCAPE);
		Check(hli::menu.IsOpen(), "Esc lets go of the pointer first");
		game_keys.clear();
		Press('t');
		Check(game_keys.size() == 1, "the player has the keys again");
		Press(K_F9);
		Check(!hli::menu.IsOpen(), "the same key closes the menu");
		Press(K_F9);
		Check(hli::menu.IsOpen(), "and opens it again");
		hud_vid_init();
		Check(hli::menu.IsOpen(), "it stays open after loading a save");
		Press(K_ESCAPE);
		Check(!hli::menu.IsOpen() && !engine_menu, "Esc closes the menu, and not the one of the game");
		Run("hli_npc_track_del");

		// Without a key for the pointer, the menu has everything.
		cvars["hli_menu_keys"] = "pointer=NONE open=F8";
		Press(K_F8);
		Frame();
		game_keys.clear();
		Press('o');
		Press('w');
		Check(game_keys.empty() && hli::menu.Tab() == 3, "the menu has all keys");
		Press(K_F8);
		Check(!hli::menu.IsOpen(), "its own key closes it");
		cvars["hli_menu_keys"] = "";

		Press(K_F9);
		keys_off = true;
		Fire(BXT_EVENT_FRAME);
		Check(!hli::menu.IsOpen(), "it's closed while the keybinds are off");
		keys_off = false;
		Frame();
	}

	void TestPicking()
	{
		cvars["hli_npc_track_all"] = "0";
		cvars["hli_menu_position"] = "0 0";
		cvars["hli_menu_size"] = "20 3";
		// The menu isn't in front of the monsters.
		for (auto& edict : edicts)
			if (&edict != edicts && &edict != &edicts[1])
				edict.v.origin.z = -150;
		binds["hli_menu"] = "F9";
		Press(K_F9);
		key_event(K_ALT, 1);
		Frame();
		MoveTo(width / 2 - 200.0f, height / 2 + 130.0f);
		Has("41: monster_human_grunt");
		SavePicture("picking");
		Press(K_MOUSE1);
		Frame();
		Check(hli::pages::Selected() && hli::pages::Selected()->index == 41, "clicking a monster in the level");
		Check(Points(BXT_LINES) == 24, "the selected one has a box");
		MoveTo(width / 2 - 78.0f, height / 2 + 130.0f);
		Has("42: monster_human_grunt");
		Press(K_MWHEELDOWN);
		Frame();
		Press(K_MOUSE1);
		Frame();
		Check(hli::pages::Selected()->index != 42, "the mouse wheel goes to the next one");

		// Behind a wall. The eyes look along the y axis, a bit up like in ToScreen().
		has_wall = true;
		const float length = std::sqrt(1.01f);
		modelview[2] = 0;
		modelview[6] = -1 / length;
		modelview[10] = -0.1f / length;
		MoveTo(width / 2 + 200.0f, height / 2 + 130.0f);
		Frame();
		Press(K_MOUSE1);
		Frame();
		Check(hli::pages::Selected()->index != 60, "nothing behind a wall");
		has_wall = false;
		Frame();
		Press(K_MOUSE1);
		Frame();
		Check(hli::pages::Selected()->index == 60, "without the wall");

		// With the menu closed until then.
		Press('p');
		Frame();
		Check(!hli::menu.IsOpen(), "the menu is closed for picking");
		key_event(K_ALT, 0);
		Has("Click a monster.");
		MoveTo(width / 2 - 200.0f, height / 2 + 130.0f);
		Press(K_MOUSE1);
		Frame();
		Check(hli::menu.IsOpen() && hli::pages::Selected()->index == 41, "picking opens the menu again");
		Press(K_ESCAPE);
		Run("hli_pick");
		Frame();
		game_keys.clear();
		Press('w');
		Check(game_keys.size() == 1, "walking while picking");
		Press(K_ESCAPE);
		Frame();
		Check(!hli::menu.IsOpen(), "Esc stops picking");
		HasNot("Click a monster.");

		// In the view of a camera, which is in a corner.
		Press(K_F9);
		key_event(K_ALT, 1);
		Frame();
		cvars["hli_menu_position"] = cvars["hli_menu_size"] = "";
	}

	void TestDemo()
	{
		key_event(K_ALT, 0);
		Press(K_ESCAPE);
		Check(!hli::menu.IsOpen(), "closed before the demo");
		for (auto& edict : edicts)
			edict.v.origin.z = 0;
		cvars["hli_npc_track_all"] = cvars["hli_npc_spawnflags"] = cvars["hli_squads"] = "1";
		demo.clear();
		recording = true;
		Fire(BXT_EVENT_DEMO_RECORD);
		Run("hli_npc_track_name", { "Bob" });
		for (int i = 0; i < 3; ++i)
			Frame();
		const auto count = demo.size();
		edicts[43].free = true;
		Frame();
		Check(count == 2 && demo.size() == 3 && demo.back().size() < 40, "only what changed is saved");
		edicts[43].free = false;
		const auto recorded = demo;
		Run("hli_npc_track_del");

		std::vector<std::string> luau;
		std::ifstream file(HLI_DEMO, std::ios::binary);
		for (std::uint32_t length; file.read(reinterpret_cast<char*>(&length), sizeof(length));) {
			luau.emplace_back(length, '\0');
			file.read(&luau.back()[0], length);
		}
		Check(!luau.empty(), "the demo from version 2.0 is there");
		for (const auto& messages : { recorded, luau }) {
			const bool own = messages == recorded;
			const std::string which = own ? "our demo: " : "a demo from version 2.0: ";
			prints.clear();
			PlayDemo(messages);
			Check(prints.empty(), which + "nothing is wrong");
			Has("Squad leader");
			Has("Squad of 41");
			Has("Level: 3, irritation: 2, spheres: 14");
			Has("2147483648 Fall to ground");
			Has("57: monster_scientist - sci_door");
			if (own) {
				Has("41: Bob (monster_human_grunt)");
				Has("Task: Wait (1.5)");
				HasNot("43: monster_human_grunt");
			} else {
				Has("43: monster_human_grunt");
			}
			cvars["hli_sound_range"] = "1";
			Frame();
			Check(Points(BXT_LINES) >= 32 * 3 * 2, which + "the range of the sound");
			cvars["hli_sound_range"] = "0";

			// The engine opens its own menu for keys while a demo plays, but not for these.
			engine_menu = false;
			Press(K_F9);
			Check(hli::menu.IsOpen(), which + "the menu opens");
			Frame();
			key_event(K_ALT, 1);
			Frame();
			Click("42: monster_human_grunt");
			Check(hli::pages::Selected() && hli::pages::Selected()->index == 42, which + "selecting a monster");
			key_event(K_ALT, 0);
			Press('t');
			Frame();
			Check(hli::pages::Selected()->tracked, which + "keys work without the pointer");
			Press(K_ESCAPE);
			Check(!hli::menu.IsOpen() && !engine_menu, which + "the engine doesn't open its menu");
			StopDemo();
		}

		// Data that isn't complete.
		prints.clear();
		auto broken = recorded[0];
		broken.resize(broken.size() / 2 + 3);
		PlayDemo({ broken });
		Check(prints.size() == 1, "broken data has one message");
		StopDemo();
		prints.clear();
		PlayDemo({ "\x07" });
		Check(Printed("another version"), "data from another version");
		StopDemo();
	}
}

int main()
{
	if (!UseRealImage())
		MakeImage();
	MakeLevel();
	const auto api = MakeApi();
	Check(bxt_plugin_main(&api, nullptr) == 1, "the plugin loads");
	Fire(BXT_EVENT_FRAME);
	Check(create_move != nullptr, "the mouse is hooked");
	Fire(BXT_EVENT_MAP);

	if (const auto size = std::getenv("HLI_SCREEN"))
		std::istringstream(size) >> width >> height;
	TestFilters();
	TestSmooth();
	TestTexts();
	TestCommands();
	TestMenu();
	TestPicking();
	TestDemo();
	Fire(BXT_EVENT_UNLOAD);
	std::cout << (failures ? std::to_string(failures) + " failed\n" : "All tests passed\n");
	return failures != 0;
}
