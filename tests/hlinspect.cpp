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
#include <filesystem>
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
#include "presets.hpp"
#include "smooth.hpp"
#include "track.hpp"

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
		std::cout << "FAILED: " << what << std::endl;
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
	bool in_menu = false;
	hli::Area window; // The last one with round corners and a line around it.

	// The shared pointer of the plugin system, and another menu that can take it.
	bool pointer_shown = false, pointer_lost = false, key_is_down = false, key_kept = false;
	float pointer_x = 0, pointer_y = 0;
	std::set<int> down_in_game, down_in_plugin, kept_keys;
	bxt_menu_look look = { 1280, 720, 1, 13, 26, 1, { 1, 0.69f, 0.1f, 1 }, { 0.06f, 0.07f, 0.08f, 0.96f }, { 0.14f, 0.15f, 0.17f, 1 },
		{ 0.19f, 0.2f, 0.23f, 1 }, { 0.96f, 0.96f, 0.95f, 1 }, { 0.75f, 0.77f, 0.8f, 1 }, { 0.34f, 0.36f, 0.38f, 1 }, { 0.21f, 0.22f, 0.24f, 1 },
		{ 1, 0.58f, 0.55f, 1 }, 0 };
	// Whether the plugin system counts the menu as open, and whether it did when the pointer was taken.
	bool told_menu = false, told_before_pointer = false;

	void Fire(bxt_event event, const char* text = "")
	{
		for (const auto& handler : events[event])
			handler.first(nullptr, text, handler.second);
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

	void GameHudRedraw()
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

	bool IsMouseKey(int key)
	{
		return (key >= K_MOUSE1 && key < K_MOUSE1 + 5) || key == K_MWHEELUP || key == K_MWHEELDOWN;
	}

	void TellKey(int key, bool down)
	{
		auto name = hli::KeyName(key);
		for (auto& letter : name)
			letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
		key_is_down = down;
		Fire(BXT_EVENT_KEY, name.c_str());
	}

	void SendKey(int key, int down)
	{
		if (!down) {
			const bool was_kept = kept_keys.erase(key) != 0, was_in_game = down_in_game.erase(key) != 0;
			if (down_in_plugin.erase(key) && pointer_shown)
				TellKey(key, false);
			if (!was_kept || was_in_game)
				key_event(key, 0);
			return;
		}
		if (!pointer_shown || key == '`' || console || (!IsMouseKey(key) && down_in_game.count(key))) {
			if (!pointer_shown)
				down_in_game.insert(key);
			key_event(key, 1);
			return;
		}
		down_in_plugin.insert(key);
		key_kept = false;
		TellKey(key, true);
		if (key == K_ESCAPE && !key_kept && pointer_shown) {
			pointer_shown = false;
			pointer_lost = true;
		}
		if (key_kept || key == K_ESCAPE || IsMouseKey(key)) {
			kept_keys.insert(key);
			return;
		}
		down_in_game.insert(key);
		key_event(key, 1);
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
		api.version = 12;
		api.menu_open = [](bxt_plugin*, int open) -> int {
			if (open && (level.empty() || hidden || keys_off))
				return 0;
			told_menu = open != 0;
			return 1;
		};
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
		api.symbol = [](bxt_plugin*, const char*, const char*) -> void* { return nullptr; };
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
		api.mouse_show = [](bxt_plugin*, float) -> int {
			if (level.empty() || hidden || keys_off)
				return 0;
			pointer_lost = false;
			if (!pointer_shown) {
				told_before_pointer = told_menu;
				pointer_x = width / 2.0f;
				pointer_y = height / 2.0f;
				down_in_plugin.clear();
			}
			pointer_shown = true;
			return 1;
		};
		api.mouse_hide = [](bxt_plugin*) { pointer_shown = false; };
		api.mouse_position = [](bxt_plugin*, int* x, int* y) -> int {
			*x = static_cast<int>(pointer_x);
			*y = static_cast<int>(pointer_y);
			return pointer_shown;
		};
		api.key_down = [](bxt_plugin*) -> int { return key_is_down; };
		api.keep_key = [](bxt_plugin*) { key_kept = true; };
		api.menu_look = [](bxt_plugin*, bxt_menu_look* out, size_t) {
			look.width = static_cast<float>(width);
			look.height = static_cast<float>(height);
			*out = look;
		};
		api.menu_mouse = [](bxt_plugin*, float* x, float* y) -> int {
			*x = pointer_x;
			*y = pointer_y;
			return pointer_shown;
		};
		api.menu_begin = [](bxt_plugin*) -> int {
			in_menu = true;
			return !hidden;
		};
		api.menu_end = [](bxt_plugin*) { in_menu = false; };
		api.menu_fill = [](bxt_plugin*, float x, float y, float w, float h, const float* color, float radius) {
			picture << "<rect x='" << x << "' y='" << y << "' width='" << std::max(w, 0.0f) << "' height='" << std::max(h, 0.0f) << "' rx='" << radius << "' fill='rgb("
				<< int(color[0] * 255) << ',' << int(color[1] * 255) << ',' << int(color[2] * 255) << ")' fill-opacity='" << color[3] << "'/>\n";
		};
		api.menu_border = [](bxt_plugin*, float x, float y, float w, float h, const float* color, float radius) {
			if (radius == 7)
				window = { static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h) };
			picture << "<rect x='" << x << "' y='" << y << "' width='" << w << "' height='" << h << "' rx='" << radius << "' fill='none' stroke='rgb("
				<< int(color[0] * 255) << ',' << int(color[1] * 255) << ',' << int(color[2] * 255) << ")'/>\n";
		};
		api.menu_text = [](bxt_plugin*, float x, float y, float, float h, const char* text, const float* color, bxt_font font, bxt_align) {
			texts.push_back({ static_cast<int>(x), static_cast<int>(y), text, true });
			picture << "<text x='" << x << "' y='" << y + h / 2 + 4 << "' font-size='12' font-family='monospace' font-weight='" << (font == BXT_FONT_BOLD ? "bold" : "normal")
				<< "' xml:space='preserve' fill='rgb(" << int(color[0] * 255) << ',' << int(color[1] * 255) << ',' << int(color[2] * 255) << ")'>" << Escape(text) << "</text>\n";
		};
		api.menu_text_width = [](bxt_plugin*, const char* text, bxt_font) { return std::strlen(text) * 7.0f; };
		api.menu_circle = [](bxt_plugin*, float x, float y, float diameter, const float* color) {
			picture << "<circle cx='" << x << "' cy='" << y << "' r='" << diameter / 2 << "' fill='rgb(" << int(color[0] * 255) << ',' << int(color[1] * 255) << ','
				<< int(color[2] * 255) << ")'/>\n";
		};
		api.menu_icon = [](bxt_plugin*, float x, float y, float w, float h, bxt_icon, const float*) {
			texts.push_back({ static_cast<int>(x + w / 2 - 3), static_cast<int>(y), "CloseIcon", true });
			picture << "<path d='M" << x + w / 2 - 5 << ' ' << y + h / 2 - 5 << "l10 10m0 -10l-10 10' stroke='#bec4cb' stroke-width='2'/>\n";
		};
		return api;
	}

	// The player.

	void Frame()
	{
		texts.clear();
		vertices.clear();
		picture.str("");
		game_time += 0.1f;
		globals.time = game_time;
		if (std::exchange(pointer_lost, false))
			Fire(BXT_EVENT_MOUSE_LOST);
		if (pointer_shown && !console) {
			pointer_x = std::max(std::min(pointer_x + std::exchange(mouse_right, 0.0f), width - 1.0f), 0.0f);
			pointer_y = std::max(std::min(pointer_y + std::exchange(mouse_down, 0.0f), height - 1.0f), 0.0f);
		} else if (!playing) {
			GameCreateMove(0.01f, nullptr, 1);
		}
		Fire(BXT_EVENT_WORLD);
		GameHudRedraw();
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
		SendKey(key, 1);
		SendKey(key, 0);
	}

	void MoveTo(float x, float y)
	{
		float now_x, now_y;
		mouse_right = x - pointer_x;
		mouse_down = y - pointer_y;
		Frame();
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

	std::filesystem::path preset_file; // The plugin looks for it next to this program.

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
		Check(Points(BXT_LINES) == 36 * 24, "a box for every tracked monster");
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

	// Clicks the value at the end of the row with this text.
	void ClickValue(const std::string& text, const std::string& value)
	{
		// The same text can also be somewhere else, for example over the details.
		const auto found = std::find_if(texts.begin(), texts.end(), [&](const auto& one) {
			return one.text == value && std::any_of(texts.begin(), texts.end(), [&](const auto& row) {
				return row.y == one.y && row.x < one.x && row.text.find(text) != std::string::npos;
			});
		});
		Check(found != texts.end(), "\"" + text + "\" has the value \"" + value + "\"");
		if (found == texts.end())
			return;
		MoveTo(found->x + 3.0f, found->y + 5.0f);
		Press(K_MOUSE1);
		Frame();
	}

	bool IsTracked(int index)
	{
		for (const auto& monster : hli::Everyone())
			if (monster.index == index)
				return monster.tracked;
		return false;
	}

	void TestTracking()
	{
		const auto find = [](int index) {
			for (const auto& monster : hli::Everyone())
				if (monster.index == index)
					return monster;
			return hli::KnownMonster();
		};
		cvars["hli_npc_track_all"] = "0";
		cvars["hli_npc_text"] = cvars["hli_bbox"] = "1";
		Frame();
		Check(texts.empty() && vertices.empty(), "nothing is tracked at first");
		hli::Track(find(42), true);
		Frame();
		Check(Points(BXT_LINES) == 24, "only the tracked one has a box");
		Has("monster_human_grunt");
		cvars["hli_npc_text"] = "0";
		Frame();
		Check(texts.empty() && Points(BXT_LINES) == 24, "without the text");
		cvars["hli_npc_text"] = "1";

		hli::TrackType("monster_human_grunt", true);
		Check(IsTracked(41) && IsTracked(42) && IsTracked(43) && !IsTracked(57), "tracking a type");
		MakeMonster(70, "monster_human_grunt", 0, 1, 0);
		Check(IsTracked(70), "one that appears later");
		edicts[70] = {};
		hli::Track(find(43), false);
		Check(IsTracked(41) && !IsTracked(43), "one of a tracked type is hidden");
		hli::TrackType("monster_human_grunt", true);
		Check(IsTracked(43), "tracking the type again also has that one");
		hli::TrackType("monster_human_grunt", false);
		Check(!IsTracked(41) && !IsTracked(42), "stopping a type also stops the ones that were tracked before");
		hli::TrackType("monster_barnacle", true);
		Check(IsTracked(61), "a type that is left out of all can be tracked");
		hli::TrackType("monster_barnacle", false);
		hli::TrackType("monster_scientist_dead", true);
		Check(IsTracked(62), "a type that is always dead can be tracked");
		hli::StopTracking();
		Check(!IsTracked(62), "nothing is tracked again");

		cvars["hli_npc_track_all"] = "1";
		Check(IsTracked(41) && !IsTracked(61), "all without the ones that are left out");
		hli::Track(find(41), false);
		Check(!IsTracked(41) && IsTracked(42), "hiding one");
		Check(find(42).text == "monster_human_grunt", "the hidden one doesn't have a number");
		hli::Track(find(41), true);
		hli::TrackType("monster_human_grunt", false);
		Check(!IsTracked(41) && !IsTracked(42), "hiding a type");
		hli::TrackType("monster_human_grunt", true);
		Check(IsTracked(41) && IsTracked(42), "showing it again");
		Check(cvars["hli_npc_track_excluded"] == hli::filter::DEFAULTS, "no other filter stays");
		hli::TrackType("monster_human_*", false);
		hli::TrackType("monster_human_grunt", true);
		Check(IsTracked(41), "a type is shown although a filter with * hides it");
		hli::TrackType("monster_human_grunt", false);
		Check(!IsTracked(41), "and hidden again");
		hli::filter::left_out.Clear();
		hli::filter::AddDefaults();
		hli::StopTracking();
		cvars["hli_bbox"] = "0";
	}

	void TestMenu()
	{
		binds = { { "hli_menu", "F9" }, { "+forward", "w" }, { "+moveleft", "a" }, { "+use", "e" }, { "impulse 100", "f" } };
		const auto taller = std::exchange(cvars["hli_menu_size"], "");
		// With a bar for switching menus at the top of the screen.
		look.top = 24;
		// With the pointer from the start, and one menu at a time.
		Check(cvars["hli_menu_keep_pointer"] == "1", "the pointer is kept on at first");
		Press(K_F9);
		Frame();
		Check(hli::menu.IsOpen() && pointer_shown, "the menu opens with the shared pointer");
		Check(told_menu && told_before_pointer, "the plugin system is told first");
		Check(window.y >= look.top, "the menu is below the bar for switching menus");
		pointer_shown = false;
		Frame();
		Check(hli::menu.IsOpen() && pointer_shown, "a pointer that went without a word is taken again");
		Check(window.width == 650 && window.height == 514, "it's as big as the Plugins menu at first");
		cvars["hli_menu_size"] = taller;
		const auto titles = [] { return std::count_if(texts.begin(), texts.end(), [](const auto& text) { return text.text == "HLinspect"; }); };
		Fire(BXT_EVENT_LABELS); // For a view of a camera.
		Check(titles() == 1, "the menu is only on the screen, not in each view");
		game_keys.clear();
		Press('w');
		Press(K_TAB);
		Frame();
		Check(game_keys == std::vector<int>({ 'w' }) && hli::menu.Tab() == 1, "the player walks, and Tab is the menu's");
		// Another plugin takes the pointer.
		pointer_shown = false;
		pointer_lost = true;
		Frame();
		Check(!hli::menu.IsOpen() && !pointer_shown && !told_menu, "another menu closes this one");
		Frame();
		Check(!pointer_shown, "and the pointer isn't taken back");
		Press(K_F9);
		Frame();
		Check(hli::menu.IsOpen() && pointer_shown, "it opens again");
		hli::menu.ShowTab(0);
		Press(K_ESCAPE);
		Frame();
		Check(!hli::menu.IsOpen() && !pointer_shown && !engine_menu && !told_menu, "Esc closes it");
		// A level that ends takes the pointer, and the menu stays for the next one.
		Press(K_F9);
		Frame();
		const auto same_level = level;
		level.clear();
		pointer_shown = false;
		pointer_lost = true;
		Frame();
		Check(hli::menu.IsOpen() && !told_menu, "the menu stays while a level loads");
		level = same_level;
		Frame();
		Check(hli::menu.IsOpen() && pointer_shown && told_menu, "and the plugin system is told about it again");
		hli::menu.ShowTab(0);
		Press(K_ESCAPE);
		Frame();
		look.top = 0; // The checks below are for lists with all their rows.
		// The player holds the key for the pointer.
		cvars["hli_menu_keep_pointer"] = "0";
		Frame();
		Press(K_F9);
		Check(hli::menu.IsOpen(), "a bind opens the menu");
		Frame();
		Has("Tracked: 0");
		Has("Others here: 37");
		Has("Hold ALT to use the mouse");
		Check(!pointer_shown && told_menu, "the menu counts as open without the pointer too");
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

		SendKey(K_ALT, 1);
		Frame();
		Click("41: monster_human_grunt");
		Has("Squad of 2");
		Has("Spawn flags: 164");
		Check(angles[1] == before, "the player doesn't turn with the pointer");
		Press('w');
		Check(game_keys == std::vector<int>({ 'w' }), "the player can always walk");
		SavePicture("monsters");
		Check(!hli::pages::Selected()->tracked, "clicking the name only selects it");
		ClickValue("41: monster_human_grunt", "track");
		Check(IsTracked(41), "the button in the row");
		Has("Tracked: 1");
		ClickValue("41: monster_human_grunt", "remove");
		Check(!IsTracked(41), "and back");
		Click("Track this monster");
		Press('t');
		Frame();
		Check(!hli::pages::Selected()->tracked, "the key of a button");
		ClickValue("monster_human_grunt (3)", "track type");
		Check(IsTracked(41) && IsTracked(43), "a whole type");
		Has("monster_human_grunt (3)");
		ClickValue("monster_human_grunt (3)", "remove type");
		Check(!IsTracked(43), "no type");
		ClickValue("41: monster_human_grunt", "track");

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
		Press(K_DOWNARROW); // The first one is the type.
		Frame();
		Check(hli::pages::Selected()->index == 42, "the arrows go to the next monster");

		// What a right click shows.
		Click("57: monster_scientist", K_MOUSE1 + 1);
		Has("Track all of monster_scientist");
		SavePicture("dropdown");
		Click("Track all of monster_scientist");
		Check(cvars["hli_npc_track_types"] == "monster_scientist", "tracking a type");
		SavePicture("tracked");
		Press('l');
		Frame();
		Check(cvars["hli_npc_track_types"] == "" && !IsTracked(57) && IsTracked(41), "and not anymore");
		Click("  57: monster_scientist", K_MOUSE1 + 1);
		Click("Track only this one");
		Check(IsTracked(57) && !IsTracked(41), "only this one");
		Press('m');
		Frame();
		Has("Tracked: 35");
		Press(K_HOME);
		Frame();
		ClickValue("41: bob", "hide");
		Check(!IsTracked(41) && IsTracked(42), "hiding one of all");
		SavePicture("all");
		Click("Stop tracking all");
		Has("Tracked: 0");
		Check(cvars["hli_npc_track_all"] == "0", "not all anymore");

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
		Click("Monsters");
		for (int i = 0; i < 60; ++i)
			Press(K_MWHEELDOWN);
		MoveTo(Find("headcrab")->x, Find("headcrab")->y);
		for (int i = 0; i < 20; ++i)
			Press(K_MWHEELDOWN);
		Frame();
		Click("Track a type or a name");
		Type("monster_head*");
		Press(K_ENTER);
		Frame();
		Has("Tracked: monster_head*");
		Check(IsTracked(100) && !IsTracked(41), "a type with *");
		hli::StopTracking();
		Frame();
		Press(K_TAB);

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
		Has("Size and colors: see the Plugins menu");
		HasNot("Transparency");
		SavePicture("options");
		Frame();
		// The button at the bottom has the same name.
		const auto key_row = std::find_if(texts.begin(), texts.end(), [](const auto& text) { return text.text == "Track"; });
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
		const auto title = Find("HLinspect");
		look.top = 24;
		Frame();
		MoveTo(title->x + 2.0f, title->y + 5.0f);
		SendKey(K_MOUSE1, 1);
		MoveTo(width - 2.0f, height - 2.0f);
		SendKey(K_MOUSE1, 0);
		Frame();
		Check(cvars["hli_menu_position"] == "1.0000 1.0000", "the menu is in the corner, at " + cvars["hli_menu_position"]);
		Has("CloseIcon");
		cvars["hli_menu_position"] = "0 0";
		Frame();
		Check(window.y == 24, "the top of the screen is the bar's");
		look.top = 0;
		Frame();
		// Only the right and the bottom change the size.
		const auto old_window = window;
		MoveTo(old_window.x + 1.0f, old_window.y + 1.0f);
		SendKey(K_MOUSE1, 1);
		MoveTo(old_window.x + 41.0f, old_window.y + 61.0f);
		SendKey(K_MOUSE1, 0);
		Frame();
		Check(window.width == old_window.width && window.height == old_window.height, "the top left doesn't change the size");
		cvars["hli_menu_position"] = "0 0";
		Frame();
		MoveTo(window.x + window.width - 4.0f, window.y + window.height - 4.0f);
		SendKey(K_MOUSE1, 1);
		MoveTo(window.x + window.width + 60.0f, window.y + window.height - 70.0f);
		SendKey(K_MOUSE1, 0);
		Frame();
		Check(window.x == old_window.x && window.y == old_window.y && window.width > old_window.width && window.height < old_window.height && cvars["hli_menu_size"] != "",
			"the corner at the bottom right changes the size");
		cvars["hli_menu_position"] = "";
		cvars["hli_menu_size"] = "25 16";

		// A right click on a free place keeps the pointer.
		MoveTo(width - 5.0f, 5);
		Press(K_MOUSE1 + 1);
		SendKey(K_ALT, 0);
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

		// The pointer can stay on.
		Press(K_F9);
		SendKey(K_ALT, 1);
		Press('k');
		Frame();
		SendKey(K_ALT, 0);
		Check(cvars["hli_menu_keep_pointer"] == "1", "its key");
		Press('o');
		Check(hli::menu.Tab() == 3, "the menu has the keys without holding one");
		Press('o');
		game_keys.clear();
		Press('w');
		Check(game_keys.size() == 1, "the player can still walk");
		Press(K_ALT);
		Frame();
		Press('o');
		Check(hli::menu.Tab() == 0 && game_keys.size() == 2, "the key for the pointer turns it off");
		Has("Press ALT");
		Press(K_ALT);
		Press('o');
		Check(hli::menu.Tab() == 3, "and on");
		Press('o');
		Press(K_ESCAPE);
		Check(!hli::menu.IsOpen() && !engine_menu, "Esc closes the menu");
		Press(K_F9);
		Frame();
		Press('k');
		Check(cvars["hli_menu_keep_pointer"] == "0", "it's on when the menu opens");
		Frame();
		game_keys.clear();
		Press('t');
		Check(game_keys.size() == 1, "it's off again");
		Press(K_F9);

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
		SendKey(K_ALT, 1);
		Frame();
		MoveTo(width / 2 - 200.0f, height / 2 + 130.0f);
		Has("41: monster_human_grunt");
		SavePicture("picking");
		Press(K_MOUSE1);
		Frame();
		Check(hli::pages::Selected() && hli::pages::Selected()->index == 41, "clicking a monster in the level");
		Check(IsTracked(41), "that also tracks it");
		Has("41: monster_human_grunt (tracked)");
		Press(K_MOUSE1 + 1);
		Frame();
		Check(!IsTracked(41) && hli::menu.IsOpen(), "a right click stops that");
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
		SendKey(K_ALT, 0);
		Has("Click monsters to track them");
		hli::StopTracking();
		MoveTo(width / 2 - 200.0f, height / 2 + 130.0f);
		Press(K_MOUSE1);
		Frame();
		MoveTo(width / 2 - 100.0f, height / 2 + 130.0f);
		Press(K_MOUSE1);
		Frame();
		Check(!hli::menu.IsOpen() && IsTracked(41) && IsTracked(42), "picking several");
		Press(K_MOUSE1 + 1);
		Frame();
		Check(!IsTracked(42), "a right click while picking");
		Press(K_ESCAPE);
		Check(hli::menu.IsOpen(), "the menu opens again after picking");
		Press(K_ESCAPE);
		Run("hli_pick");
		Frame();
		game_keys.clear();
		Press('w');
		Check(game_keys.size() == 1, "walking while picking");
		Press(K_ESCAPE);
		Frame();
		Check(!hli::menu.IsOpen(), "Esc stops picking");
		HasNot("Click monsters");

		// In the view of a camera, which is in a corner.
		Press(K_F9);
		SendKey(K_ALT, 1);
		Frame();
		cvars["hli_menu_position"] = "";
		cvars["hli_menu_size"] = "25 16";
	}

	// Everything in the level is made anew, and the player could be on another map.
	void Enter(const std::string& map)
	{
		level = "maps/" + map + ".bsp";
		for (int i = 2; i < EDICTS; ++i)
			if (edicts[i].pvPrivateData)
				edicts[i].serialnumber += 1000;
		Fire(BXT_EVENT_MAP);
		Frame();
	}

	void TestPresets()
	{
		using namespace hli;
		const auto track = [](int index, bool on = true) {
			for (const auto& monster : Everyone())
				if (monster.index == index)
					Track(monster, on);
		};
		const auto place = [](int index) -> float& { return edicts[index].v.origin[0]; };
		const auto fresh = [] {
			StopTracking();
			track::Clear();
			cvars["hli_routes"] = "0";
		};
		const auto text = [] {
			std::ifstream stream(preset_file);
			return std::string((std::istreambuf_iterator<char>(stream)), {});
		};
		const float first = place(41), second = place(42);
		SendKey(K_ALT, 0);
		Press(K_ESCAPE);
		std::vector<int> serials;
		for (const auto& edict : edicts)
			serials.push_back(edict.serialnumber);
		fresh();
		Enter("c1a3");

		// The monster is tracked after it has walked away, and is found again where it starts.
		place(41) = 1000;
		Frame();
		track(41);
		Rename(Everyone()[0], "Big \"B\" ob");
		TrackType("monster_scientist", true);
		cvars["hli_routes"] = "1";
		Run("hli_preset_save", { "My", "preset" });
		Check(Printed("loads by itself on c1a3"), "saving a preset for this map");
		Run("hli_preset_save", { "other" });
		Check(presets::Find("other")->map.empty(), "the map already has a preset");
		fresh();
		place(41) = first;
		Enter("c1a4");
		Check(!IsTracked(41) && !IsTracked(57), "a map without a preset");
		presets::Read(); // As after starting the game again.
		Enter("c1a3");
		Check(Printed("Loaded the preset \"My preset\" for c1a3") && cvars["hli_routes"] == "1", "the preset of a map loads by itself");
		Check(IsTracked(41) && !IsTracked(42) && IsTracked(57), "the monster is found where it starts");
		Check(Everyone()[0].name == "Big \"B\" ob", "its name");

		// Loading a save on the same map keeps what has changed.
		track(42);
		cvars["hli_routes"] = "0";
		Enter("c1a3");
		Check(IsTracked(41) && IsTracked(42) && cvars["hli_routes"] == "0", "the preset doesn't load again on the same map");
		Run("hli_preset_load", { "my", "PRESET" });
		Check(IsTracked(41) && !IsTracked(42) && cvars["hli_routes"] == "1", "loading it again");
		fresh();
		place(41) = 1000;
		Run("hli_preset_load", { "My preset" });
		Check(IsTracked(41) && track::All().size() == 1, "loading it after the monster has walked away");
		place(41) = first;

		// A monster that comes with the player stays tracked, although the preset doesn't have it.
		fresh();
		Enter("c1a2");
		track(43);
		Frame();
		Enter("c1a3");
		Check(IsTracked(43) && IsTracked(41), "the company of the player stays tracked");

		cvars["hli_preset_auto"] = "0";
		fresh();
		Enter("c1a2");
		Enter("c1a3");
		Check(!IsTracked(41) && cvars["hli_routes"] == "0", "not by itself");
		cvars["hli_preset_auto"] = "1";

		// For several maps.
		cvars["hli_bbox"] = "1";
		Run("hli_preset_save", { "other" });
		cvars["hli_bbox"] = "0";
		Run("hli_preset_map", { "other", "c1*" });
		Enter("c1a2");
		Check(cvars["hli_bbox"] == "1", "a preset for several maps");
		cvars["hli_bbox"] = "0";
		Enter("c1a5");
		Check(cvars["hli_bbox"] == "0", "changes stay on the next map with the same preset");
		Enter("c1a3");
		Check(IsTracked(41), "the exact map wins");
		Run("hli_preset_map", { "other", "c1a3" });
		Check(Printed("\"My preset\" doesn't anymore") && presets::Find("My preset")->map.empty(), "only one for a map");
		Run("hli_preset_map", { "My preset", "c1a3" });

		// Lists of maps.
		Run("hli_preset_map", { "other", "c1a4 / c1a5/c1a3" });
		Check(presets::Find("other")->map == "c1a4/c1a5/c1a3", "a list of maps");
		Run("hli_preset_map", { "My preset", "c1a3" });
		Check(Printed("is now only for c1a4/c1a5") && presets::Find("other")->map == "c1a4/c1a5", "one of them is taken");
		cvars["hli_bbox"] = "0";
		Enter("c1a5");
		Check(cvars["hli_bbox"] == "1", "a map in the list");
		cvars["hli_bbox"] = "0";
		Enter("c1a50");
		Check(cvars["hli_bbox"] == "0", "only the maps in the list");

		// Saves, in which the monsters are somewhere else. What the preset learns while playing is there after a restart.
		const auto load_save = [&](float time) {
			Enter("c1a50");
			track::Clear();
			StopTracking();
			presets::Read();
			game_time = time;
			Enter("c1a3");
		};
		fresh();
		Enter("c1a3");
		Run("hli_npc_track_del");
		track(100);
		track(60);
		Run("hli_preset_save", { "My preset" });
		const float crab = place(100), boss = place(60);
		for (int i = 0; i < 20; ++i) {
			place(100) += 100;
			Frame();
		}
		const float saved_time = game_time, saved_place = place(100);
		for (int i = 0; i < 50; ++i) {
			place(100) += 100;
			Frame();
		}
		place(101) = saved_place + 20; // Another one is there later.
		Enter("c1a50");
		place(100) = saved_place;
		place(101) = crab + 1;
		load_save(saved_time);
		Check(IsTracked(100) && !IsTracked(101), "a monster in a save from after tracking it");
		place(100) = -9000;
		place(101) = -9100;
		for (int i = 102; i < 130; ++i)
			place(i) -= 20000;
		place(60) = 7000;
		load_save(3);
		Check(IsTracked(100) && !IsTracked(101), "as many as before, so their order tells it");
		edicts[100].free = true;
		load_save(3);
		Check(!IsTracked(101), "no wrong one when it isn't known");
		Check(IsTracked(60), "the only one of its kind is found anywhere");
		height = 1080; // For more rows.
		cvars["hli_menu_size"] = "25 20";
		Press(K_F9);
		SendKey(K_ALT, 1);
		Frame();
		Has("Tracked, but not found here: 1");
		SavePicture("missing");
		Click("101: monster_headcrab", K_MOUSE2);
		Click("This is monster_headcrab");
		Check(IsTracked(101), "the player tells which one it is");
		HasNot("not found here");
		SendKey(K_ALT, 0);
		Press(K_ESCAPE);
		load_save(3);
		Check(IsTracked(101), "then it's found the next time");
		edicts[100].free = false;
		fresh();

		// The houndeyes and headcrabs of c1a4b in two real saves. In the second one a bullsquid is gone, so the numbers after it
		// are smaller by one, and headcrab 87 is far from where it was in the first one.
		struct Real { int index; const char* classname; float x, y, z; };
		const std::vector<Real> saves[] = {
			{ { 87, "monster_babycrab", 9, -1180, -1015.97f }, { 88, "monster_babycrab", -20, -1256, -1015.97f }, { 89, "monster_houndeye", 520, -1624, -1015.97f },
				{ 91, "monster_houndeye", 464, -1840, -1015.97f }, { 103, "monster_houndeye", 547.27f, -1532.32f, -1015.97f }, { 104, "monster_bullchicken", -560, 228, -1353 },
				{ 121, "monster_houndeye", 576, -1408, -1015.97f }, { 144, "monster_houndeye", 272, -1391, -1015.97f }, { 154, "monster_houndeye", 877.57f, -1348.66f, -1005.97f } },
			{ { 87, "monster_babycrab", -506.95f, -583.94f, -1411.97f }, { 88, "monster_babycrab", -20, -1256, -1015.97f }, { 89, "monster_houndeye", 533.36f, -1482.84f, -1015.97f },
				{ 91, "monster_houndeye", 604.88f, -1456.84f, -1006.12f }, { 103, "monster_houndeye", 500.11f, -1435.17f, -1015.97f }, { 120, "monster_houndeye", 540.96f, -1440.81f, -1015.97f },
				{ 143, "monster_houndeye", 272, -1391, -1015.97f }, { 153, "monster_houndeye", 576, -1408, -1015.97f } },
		};
		const std::vector<edict_t> others(edicts, edicts + EDICTS);
		const auto load_real = [&](int which, float time) {
			for (int i = 2; i < EDICTS; ++i)
				edicts[i] = {};
			for (const auto& real : saves[which])
				MakeMonster(real.index, real.classname, real.x, 1, 0).v.origin = Vector(real.x, real.y, real.z);
			game_time = time;
			Enter("c1a4b");
		};
		for (const int first_save : { 0, 1 }) {
			const float times[] = { 12.142f, 29.248f };
			fresh();
			load_real(first_save, times[first_save]);
			track(87);
			track(first_save ? 153 : 154);
			Run("hli_preset_save", { "real" });
			for (const bool restarted : { false, true }) {
				if (restarted) {
					Enter("c1a50");
					fresh();
					presets::Read();
				}
				load_real(!first_save, times[!first_save]);
				Check(IsTracked(87) && !IsTracked(88), "headcrab 87 is the same in both saves");
				Check(IsTracked(first_save ? 154 : 153) && !IsTracked(first_save ? 121 : 120), "the houndeye with another number");
				load_real(first_save, times[first_save]);
				Check(IsTracked(87) && IsTracked(first_save ? 153 : 154), "and back");
			}
			Run("hli_preset_delete", { "real" });
		}
		std::copy(others.begin(), others.end(), edicts);

		place(100) = crab;
		place(101) = crab + 1;
		for (int i = 102; i < 130; ++i)
			place(i) += 20000;
		place(60) = boss;
		fresh();
		Enter("c1a50");
		Enter("c1a3");
		Check(IsTracked(100) && !IsTracked(101), "still where the level starts");
		Run("hli_npc_track_del");
		track(41);
		TrackType("monster_scientist", true);
		Run("hli_preset_save", { "My preset" });

		// What another version has saved stays.
		auto saved = text();
		saved.insert(saved.find("hli_bbox"), "something_new \"1 2\"\n");
		std::ofstream(preset_file) << saved;
		Run("hli_preset_list");
		Run("hli_preset_delete", { "other" });
		Check(!presets::Find("other") && text().find("something_new \"1 2\"") != std::string::npos, "unknown values stay");
		Run("hli_preset_load", { "other" });
		Check(Printed("There's no preset"), "one that isn't there");

		// The menu.
		Press(K_F9);
		SendKey(K_ALT, 1);
		Frame();
		Click("Presets");
		Has("this map is c1a3");
		Click("My preset (c1a3)");
		Has("What it has");
		Has("monster_scientist");
		SavePicture("presets");
		Click("Save as a new preset");
		Type("menu");
		Press(K_ENTER);
		Frame();
		Check(presets::Find("menu") != nullptr, "saving in the menu");
		Click("Name of the preset");
		for (int i = 0; i < 4; ++i)
			Press(K_BACKSPACE);
		Type("new");
		Press(K_ENTER);
		Frame();
		Check(!presets::Find("menu") && presets::Find("new"), "renaming in the menu");
		fresh();
		Frame();
		ClickValue("My preset", "load");
		Check(IsTracked(41), "loading in the menu");
		Click("My preset (c1a3)", K_MOUSE2);
		Has("Replace it with what you have now");
		Click("Delete it");
		Check(!presets::Find("My preset"), "deleting in the menu");
		Click("Monsters");
		SendKey(K_ALT, 0);
		Press(K_ESCAPE);

		// A file that can't be written.
		Run("hli_preset_delete", { "new" });
		std::filesystem::remove(preset_file);
		std::filesystem::create_directory(preset_file);
		Run("hli_preset_save", { "lost" });
		Check(Printed("nothing was") && !presets::Find("lost"), "a file that can't be used");
		std::filesystem::remove(preset_file);
		presets::Read();
		place(42) = second;
		fresh();
		for (int i = 0; i < EDICTS; ++i)
			edicts[i].serialnumber = serials[i];
		cvars["hli_bbox"] = "0";
	}

	void TestDemo()
	{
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
			SendKey(K_ALT, 1);
			Frame();
			Click("42: monster_human_grunt");
			Check(hli::pages::Selected() && hli::pages::Selected()->index == 42, which + "selecting a monster");
			SendKey(K_ALT, 0);
			Press('t');
			Frame();
			Check(hli::menu.Tab() == 0 && !hli::pages::Selected()->tracked, which + "keys work without the pointer");
			cvars["hli_npc_track_all"] = "0";
			Frame();
			if (own) {
				Check(IsTracked(41) && !IsTracked(57), which + "what was tracked while recording");
				hli::TrackType("monster_human_grunt", false);
				Check(!IsTracked(41), which + "stopping the recorded ones of a type");
			}
			hli::StopTracking();
			cvars["hli_npc_track_all"] = "1";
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

int main(int, char** arguments)
{
	preset_file = std::filesystem::absolute(arguments[0]).parent_path() / "presets.txt";
	std::filesystem::remove(preset_file);
	if (!UseRealImage())
		MakeImage();
	MakeLevel();
	const auto api = MakeApi();
	Check(bxt_plugin_main(&api, nullptr) == 1, "the plugin loads");
	Fire(BXT_EVENT_FRAME);
	Fire(BXT_EVENT_MAP);

	if (const auto size = std::getenv("HLI_SCREEN"))
		std::istringstream(size) >> width >> height;
	TestFilters();
	TestSmooth();
	// Taller than at first, so that the lists have the rows that the checks look at. TestMenu also has the size at first.
	cvars["hli_menu_size"] = "25 16";
	TestTexts();
	TestCommands();
	TestTracking();
	TestMenu();
	TestPicking();
	TestPresets();
	TestDemo();
	Fire(BXT_EVENT_UNLOAD);
	std::cout << (failures ? std::to_string(failures) + " failed\n" : "All tests passed\n");
	return failures != 0;
}
