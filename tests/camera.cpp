#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <bxt_plugin.h>
#include <hlsdk.hpp>
#include "HLSDK/common/triangleapi.h"
#include "HLSDK/common/pmtrace.h"
#include "HLSDK/public/keydefs.h"

#include "camera.hpp"
#include "cameras.hpp"
#include "demos.hpp"
#include "follow.hpp"
#include "game.hpp"
#include "layout.hpp"
#include "menu.hpp"
#include "presets.hpp"
#include "camera_fakes.hpp"
#include "ffmpeg.hpp"
#include "mouse.hpp"
#include "playback.hpp"
#include "times.hpp"
#include "recording.hpp"
#include "saved.hpp"
#include "setups.hpp"
#include "undo.hpp"
#include "sound.hpp"

#include <GL/gl.h>

// From plugin.hpp, scene.hpp and game_menu.hpp, which have other things with the names of the ones here.
namespace camera
{
	extern std::unique_ptr<BxtGame> game;
	extern std::set<int> last_visible;
	PlacedCamera* Selected();
	namespace projectiles { void Forget(); }
	bool PointsBesideMenus(float& x, float& y);
	bool MenuOpen();
	bool MenuHasMouse();
	namespace pick { bool Active(); }
	namespace click { bool Holds(); }
	namespace demo { std::filesystem::path GameFolder(); }
	extern Place player_view;
	bool GameHudHidden();
	void DrawInfo(const bxt_screen& screen, const Area& picture, int top, std::vector<std::string> lines);
}

using namespace camera;

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* api, bxt_plugin* plugin);

static int checks = 0;
static int failures = 0;

#define CHECK(condition) \
	do { \
		++checks; \
		if (!(condition)) { \
			++failures; \
			std::cout << "FAILED: " << __FILE__ << ":" << __LINE__ << ": " #condition "\n"; \
		} \
	} while (0)

static bool Near(double a, double b)
{
	return std::abs(a - b) < 0.001;
}

struct FakeCameraGame : Camera::Game
{
	cl_entity_t* viewmodel = nullptr;
	cl_entity_t* player = nullptr;
	std::vector<std::pair<int, cl_entity_t*>> visible;
	bool local = true;
	std::vector<std::array<int, 4>> scissors;
	bool scissor = false;
	int clears = 0;

	cl_entity_t* ViewModel() override { return viewmodel; }
	cl_entity_t* LocalPlayer() override { return player; }
	void AddVisibleEntity(int type, cl_entity_t* entity) override { visible.emplace_back(type, entity); }
	bool LocalServer() override { return local; }
	bool VisibleSet(const Vec3&, unsigned char*, std::vector<unsigned char>& out) override { out.assign(4, 0xff); return true; }
	bool recording = false;
	bool RecordingDemo() override { return recording; }
	int visible_count = 1;
	int near_count = 1;
	int CountVisible(unsigned char* set) override { return set[0] ? near_count : visible_count; }
	// The window is twice as big as the HUD.
	void GetViewport(int v[4]) override { v[0] = v[1] = 0; v[2] = 1280; v[3] = 960; }
	void SetScissor(const int* r) override
	{
		scissor = r != nullptr;
		if (r)
			scissors.push_back({ r[0], r[1], r[2], r[3] });
	}
	void ClearToBlack() override { CHECK(scissor); ++clears; }
};

// Everything in a level goes into a demo, step by step.
static void TestDemoEverything()
{
	FakeCameraGame game;
	Camera camera(game);
	unsigned char player_set[4] = {};
	const auto entity = std::make_unique<cl_entity_t>();
	model_t model{};
	entity->model = &model;
	// Entities up to own_count are near the player, and the next ones up to near_camera are near the camera.
	const auto send = [&](int total, int own_count, int near_camera) {
		int sent = 0;
		for (int i = 1; i <= total; ++i) {
			bool added = i <= own_count;
			if (camera.CheckEntity(i, added, player_set) && i <= near_camera) {
				camera.AddedEntity(i);
				added = true;
			}
			if (!added && camera.CheckFarEntity(i)) {
				camera.AddedEntity(i, true);
				added = true;
			}
			sent += added;
		}
		return sent;
	};
	game.visible_count = 10;
	CHECK(send(100, 10, 10) == 10);
	camera.SetDemoEverything(true);
	CHECK(send(100, 10, 10) == 10 && !camera.SendsEverything());
	game.recording = true;
	CHECK(camera.SendsEverything());
	CHECK(send(100, 10, 10) == 26);
	CHECK(send(100, 10, 10) == 42);
	for (int i = 0; i < 5; ++i)
		send(100, 10, 10);
	CHECK(send(100, 10, 10) == 100);

	// The player doesn't see them, and without a camera nothing is kept for it.
	entity->index = 50;
	CHECK(camera.IsOnlyForCamera(ET_NORMAL, entity.get()));
	entity->index = 5;
	CHECK(!camera.IsOnlyForCamera(ET_NORMAL, entity.get()));
	camera.KeepForCamera(ET_NORMAL, entity.get());
	CameraView view;
	view.width = view.height = 100;
	camera.Set(&view);
	ref_params_t params{};
	params.viewport[2] = params.viewport[3] = 100;
	camera.BeginView(params, false);
	camera.EndPlayerView(params);
	camera.BeginView(params, true);
	CHECK(game.visible.empty());
	camera.EndFrame();

	// A packet is never full, and the ones near the camera are always there.
	for (int i = 0; i < 30; ++i)
		send(900, 10, 10);
	CHECK(send(900, 10, 10) > 200 && send(900, 10, 10) < 256);
	game.near_count = 150;
	CHECK(send(900, 10, 150) < 256 && send(900, 10, 150) >= 150);
	game.recording = false;
	CHECK(send(900, 10, 150) == 150);
	camera.Set(nullptr);
	CHECK(send(900, 10, 150) == 10);
	entity->index = 50;
	CHECK(!camera.IsOnlyForCamera(ET_NORMAL, entity.get()));
}

static void TestCameraViews()
{
	FakeCameraGame game;
	Camera camera(game);
	const auto viewmodel = std::make_unique<cl_entity_t>();
	const auto player = std::make_unique<cl_entity_t>();
	const auto monster = std::make_unique<cl_entity_t>();
	model_t model{};
	viewmodel->model = player->model = monster->model = &model;
	monster->index = 7;
	game.viewmodel = viewmodel.get();
	game.player = player.get();

	ref_params_t params{};
	const auto begin_frame = [&] {
		params.vieworg[0] = 11;
		params.viewangles[1] = 22;
		params.viewport[2] = 640;
		params.viewport[3] = 480;
	};

	// Nothing happens without a camera.
	begin_frame();
	CHECK(!camera.BeginView(params, false));
	camera.EndPlayerView(params);
	CHECK(params.nextView == 0 && camera.DrawingPlayer() && !camera.SkipFade());
	unsigned char player_set[4] = {};
	CHECK(!camera.CheckEntity(1, false, player_set));
	CHECK(!camera.IsOnlyForCamera(ET_NORMAL, monster.get()));
	camera.EndTriangles();
	camera.EndFrame();
	CHECK(game.scissors.empty() && game.visible.empty() && viewmodel->model == &model);

	CameraView view;
	view.origin = { 100, 200, 300 };
	view.angles = { 0, 90, 0 };
	view.x = 10;
	view.y = 20;
	view.width = 160;
	view.height = 120;
	view.fov = 45;
	float engine_fov = 106;
	camera.Set(&view);

	// Entity 7 is only near the camera.
	CHECK(!camera.CheckEntity(1, true, player_set));
	CHECK(camera.CheckEntity(7, false, player_set));
	camera.AddedEntity(7);
	CHECK(camera.IsOnlyForCamera(ET_NORMAL, monster.get()));
	CHECK(!camera.IsOnlyForCamera(ET_TEMPENTITY, monster.get()));
	game.local = false;
	CHECK(!camera.IsOnlyForCamera(ET_NORMAL, monster.get()));
	game.local = true;
	camera.KeepForCamera(ET_NORMAL, monster.get());
	camera.KeepForCamera(ET_NORMAL, monster.get());

	for (int frame = 0; frame < 2; ++frame) {
		game.scissors.clear();
		game.visible.clear();
		begin_frame();
		CHECK(!camera.BeginView(params, false));
		CHECK(params.onlyClientDraw == 0);
		camera.EndPlayerView(params);
		CHECK(params.nextView && params.vieworg[0] == 11 && camera.DrawingPlayer());
		CHECK(!camera.SkipFade());
		camera.EndTriangles();

		CHECK(camera.BeginView(params, false));
		CHECK(camera.DrawingCamera() && params.nextView && !params.onlyClientDraw);
		CHECK(params.vieworg[0] == 100 && params.vieworg[2] == 300 && params.viewangles[1] == 90);
		CHECK(Near(params.forward[1], 1) && Near(params.right[0], 1) && Near(params.up[2], 1));
		CHECK(params.viewport[0] == 10 && params.viewport[1] == 20 && params.viewport[2] == 160 && params.viewport[3] == 120);
		CHECK(game.scissors.size() == 2 && (game.scissors[1] == std::array<int, 4>{ 20, 680, 320, 240 }));
		CHECK((game.scissors[0] == std::array<int, 4>{ 18, 678, 324, 244 }));
		CHECK(!viewmodel->model);
		// The camera's field of view stays until its view is over, because the engine uses it more than once.
		camera.SetFov(engine_fov);
		camera.SetFov(engine_fov);
		CHECK(engine_fov == 45);
		CHECK(camera.SkipFade());
		// The monster was only received for the first frame.
		CHECK(game.visible.size() == (frame == 0 ? 2u : 1u));
		CHECK(game.visible.back() == std::make_pair(ET_PLAYER, player.get()));
		camera.EndTriangles();
		CHECK(game.scissor);

		CHECK(camera.BeginView(params, false));
		CHECK(!camera.DrawingCamera() && !camera.DrawingPlayer() && params.onlyClientDraw && !params.nextView);
		CHECK(engine_fov == 106);
		camera.SetFov(engine_fov);
		CHECK(engine_fov == 106);
		CHECK(params.vieworg[0] == 11 && params.viewangles[1] == 22 && params.viewport[0] == 0 && params.viewport[2] == 640);
		CHECK(game.scissor && (game.scissors.back() == std::array<int, 4>{ 0, 0, 0, 0 }));
		camera.EndTriangles();
		CHECK(!game.scissor && camera.SkipFade());
		camera.EndFrame();
		CHECK(viewmodel->model == &model && camera.DrawingPlayer() && !camera.SkipFade());
	}
	CHECK(game.clears == 2);

	// If the fade isn't seen in the player's view, nothing is drawn until the HUD.
	view.player = false;
	camera.Set(&view);
	game.visible.clear();
	begin_frame();
	camera.BeginView(params, false);
	camera.EndPlayerView(params);
	camera.BeginView(params, false);
	CHECK(!camera.SkipFade() && game.visible.empty());
	camera.SetFov(engine_fov);
	camera.BeginView(params, false);
	camera.EndTriangles();
	CHECK(game.scissor);
	camera.EndFrame();
	CHECK(!game.scissor && engine_fov == 106);

	// An engine that doesn't draw the other views, and one that keeps nextView.
	begin_frame();
	camera.BeginView(params, false);
	camera.EndPlayerView(params);
	camera.EndFrame();
	CHECK(params.nextView);
	CHECK(!camera.BeginView(params, false));
	camera.EndPlayerView(params);
	CHECK(!camera.BeginView(params, false));
	params.nextView = 0;

	// A demo that was recorded in the middle of the camera's views.
	camera.EndFrame();
	camera.NewFrame();
	begin_frame();
	params.nextView = params.onlyClientDraw = 1;
	CHECK(!camera.BeginView(params, false) && !params.onlyClientDraw && !params.nextView);
	camera.EndPlayerView(params);
	CHECK(params.nextView && camera.BeginView(params, false) && camera.DrawingCamera());
	CHECK(camera.Status().find("drawn: yes, finished: no, replaced by the demo: no\nLeft over: yes, yes") != std::string::npos);
	camera.BeginView(params, false);
	camera.EndFrame();
	params.nextView = params.onlyClientDraw = 0;
	// The small window of a spectator, where the game asks for the second view.
	camera.NewFrame();
	CHECK(!camera.BeginView(params, false));
	params.nextView = 1;
	camera.EndPlayerView(params);
	CHECK(!camera.BeginView(params, false) && params.nextView);
	params.nextView = 0;

	// The player's entities are never left out because the packet is full.
	for (const int own_count : { 50, 199, 300 }) {
		game.visible_count = own_count;
		int own = 0, extra = 0;
		for (int i = 1; i < 900; ++i) {
			const bool near_player = i > 899 - own_count;
			own += near_player;
			if (camera.CheckEntity(i, near_player, player_set)) {
				camera.AddedEntity(i);
				++extra;
			}
		}
		CHECK(own == own_count);
		CHECK(own_count == 300 ? extra == 0 : extra > 0 && own + extra < 256);
	}
	// Effects that the player can't see stay only for the camera.
	const auto effect = std::make_unique<cl_entity_t>();
	CHECK(!camera.KeepEffect(effect.get()));
	effect->model = &model;
	effect->angles[1] = 30;
	CHECK(camera.WantsEffects() && camera.KeepEffect(effect.get()));
	CHECK(effect->curstate.angles[1] == 30);
	game.visible.clear();
	begin_frame();
	camera.BeginView(params, false);
	camera.EndPlayerView(params);
	CHECK(game.visible.empty());
	camera.BeginView(params, false);
	CHECK((game.visible == std::vector<std::pair<int, cl_entity_t*>>{ { ET_NORMAL, effect.get() } }));
	camera.BeginView(params, false);
	camera.EndFrame();
	view.far_effects = false;
	camera.Set(&view);
	CHECK(!camera.WantsEffects() && !camera.KeepEffect(effect.get()));

	view.far_entities = false;
	camera.Set(&view);
	CHECK(!camera.CheckEntity(1, false, player_set));
	CHECK(!camera.CheckEntity(7, false, player_set));

	camera.Set(nullptr);
	CHECK(!camera.WantsEffects());
}

static bool gl_scissor = false;
static float gl_projection[16], gl_view[16];
extern "C" {
	void APIENTRY glGetIntegerv(GLenum, GLint* v) { v[0] = v[1] = 0; v[2] = 640; v[3] = 480; }
	void APIENTRY glGetFloatv(GLenum name, GLfloat* v)
	{
		if (name == GL_PROJECTION_MATRIX || name == GL_MODELVIEW_MATRIX)
			std::copy_n(name == GL_PROJECTION_MATRIX ? gl_projection : gl_view, 16, v);
	}
	void APIENTRY glClearColor(GLclampf, GLclampf, GLclampf, GLclampf) {}
	void APIENTRY glClear(GLbitfield) {}
	void APIENTRY glEnable(GLenum) { gl_scissor = true; }
	void APIENTRY glDisable(GLenum) { gl_scissor = false; }
	void APIENTRY glScissor(GLint, GLint, GLsizei, GLsizei) {}
}

// A game and a Bunnymod XT without anything in them.
struct Fake
{
	std::string console, ran;
	std::map<std::string, std::string> cvars;
	std::map<std::string, bxt_command_fn> commands;
	std::map<std::string, void*> users;
	std::map<int, bxt_event_fn> events;
	std::map<std::string, void*> detours;
	std::map<std::string, void*> functions; // What the game has.
	std::string level = "maps/c1a0.bsp";
	float fov = 90;
	bool recording_demo = false;
	int destination = -1;
	std::vector<cl_entity_t*> visible;
	cl_enginefunc_t client{};
	enginefuncs_t server{};
	globalvars_t globals{};
	demo_api_t demo{};
	std::array<edict_t, 20> edicts{};
	std::array<cl_entity_t, 20> entities{};
	model_t model{};
	std::map<void*, void*> hooks;
	int hook_count = 0;
	std::string drawn, selected; // The second one only has what is selected in the menu, between lines.
	std::vector<std::vector<float>> lines; // In the level.
	float angles[3] = { 10, 20, 0 };
};
static Fake fake;

template<typename T>
static T* Detour(const char* name)
{
	return reinterpret_cast<T*>(fake.detours[name]);
}

static void Command(const char* name, std::vector<const char*> args = {})
{
	// Like in Bunnymod XT, without the name of the command.
	const auto count = static_cast<int>(args.size());
	args.push_back(nullptr);
	fake.commands.at(name)(nullptr, count, args.data(), fake.users[name]);
}

static bool Printed(const char* text)
{
	return fake.console.find(text) != std::string::npos;
}

// What the engine's functions do.
static int weapons, particles, triangles, frustums, seen_effects;
static float seen_fov;
static unsigned char player_pvs[4];

static float view_x = 11;
static void __cdecl GameCalcRefdef(ref_params_t* params) { params->vieworg[0] = view_x; params->viewangles[1] = 22; params->viewangles[2] = 3; }
static int __cdecl GameZero() { return 0; }
static void __cdecl GameNothing() {}
// The variables of the engine and of Bunnymod XT that the plugin changes.
static char number_one[] = "1", number_zero[] = "0", cross_on[] = "0", cross_outline[] = "0";
static cvar_t game_cvars[] = {
	{ const_cast<char*>("crosshair"), number_one, 0, 1, &game_cvars[1] },
	{ const_cast<char*>("bxt_hud"), number_one, 0, 1, &game_cvars[2] },
	{ const_cast<char*>("bxt_disable_hud"), number_zero, 0, 0, &game_cvars[3] },
	{ const_cast<char*>("bxt_cross"), cross_on, 0, 0, &game_cvars[4] },
	{ const_cast<char*>("bxt_cross_color"), const_cast<char*>("255 0 0"), 0, 0, &game_cvars[5] },
	{ const_cast<char*>("bxt_cross_size"), const_cast<char*>("10"), 0, 10, &game_cvars[6] },
	{ const_cast<char*>("bxt_cross_gap"), const_cast<char*>("3"), 0, 3, &game_cvars[7] },
	{ const_cast<char*>("bxt_cross_thickness"), const_cast<char*>("2"), 0, 2, &game_cvars[8] },
	{ const_cast<char*>("bxt_cross_top_line"), number_one, 0, 1, &game_cvars[9] },
	{ const_cast<char*>("bxt_cross_left_line"), number_one, 0, 1, &game_cvars[10] },
	{ const_cast<char*>("bxt_cross_outline"), cross_outline, 0, 0, &game_cvars[11] },
	{ const_cast<char*>("bxt_cross_dot_size"), const_cast<char*>("3"), 0, 3, &game_cvars[12] },
	{ const_cast<char*>("m_side"), const_cast<char*>("0.8"), 0, 0.8f, &game_cvars[13] },
	{ const_cast<char*>("m_forward"), const_cast<char*>("1"), 0, 1, nullptr },
};
static cvar_t* first_cvar = game_cvars;
static int huds = 0, crosshairs = 0, crosses = 0;
static int crosshair_x = 0, crosshair_y = 0;
static void __cdecl GameCrosshair(int x, int y) { ++crosshairs; crosshair_x = x; crosshair_y = y; }
static int set_crosshairs = 0;
static void GameSetCrosshair(HSPRITE_HL, wrect_t, int, int, int) { ++set_crosshairs; }
static void RunHudEvent();
static void __cdecl GameRedraw(float, int)
{
	huds += (game_cvars[1].value != 0) + (game_cvars[2].value == 0);
	crosses += game_cvars[3].value != 0;
	// Bunnymod XT tells the plugins to draw their HUD in here.
	RunHudEvent();
}
static void __cdecl GameFrame(double) {}
static int stopped_sounds = 0;
static void __cdecl GameStopSounds() { ++stopped_sounds; }
static bool found_code = false;
static char stop_name[] = "stopsound";
static uint8_t stop_code[11] = { 0x68 };
static void __cdecl GameTriangles() { ++triangles; }
static int __cdecl GameAddEntity(int, cl_entity_t*, char*) { return 1; }
static int __cdecl GameFade() { return 100; }
static void __cdecl GameWeapon() { ++weapons; }
static void __cdecl GameParticles() { ++particles; }
static void __cdecl GameFrustum() { ++frustums; seen_fov = fake.fov; }
static int __cdecl GameAddToFullPack(entity_state_t*, int index, edict_t*, edict_t*, int, int, unsigned char* set)
{
	// Entity 7 is only near the camera.
	return index != 7 || set != player_pvs;
}
static void __cdecl GameEffects(double, double, double, TEMPENTITY**, TEMPENTITY**, int (*add)(cl_entity_t*), void (*)(TEMPENTITY*, float))
{
	seen_effects += add(&fake.entities[9]);
}

// The memory of the engine, with the parameters and its time.
static struct
{
	ref_params_t params;
	double other_time, time;
} engine;
static auto& params = engine.params;
static double frame_time;
static int demo_playing;
// The time of the first and the next packet in the demo, and where the demo started.
static double demo_start = 100, demo_begins, client_time;
static bool filter_runs = true;
static int __cdecl GameFilterTime(float passed)
{
	engine.time += passed;
	engine.other_time += passed * 2;
	frame_time = passed;
	return filter_runs;
}
// The open tab, or the selected camera or setting in the menu.
static bool IsSelected(const std::string& text) { return fake.selected.find("|" + text + "|") != std::string::npos; }
// Goes to a row of the menu by its name, or to a page of the options.
template <typename Key, typename Selected>
static void GoToName(const Key& key, const Selected& selected, const std::string& name, int up = K_UPARROW, int down = K_DOWNARROW)
{
	constexpr int MOST = 60;
	for (int i = 0; i < MOST; ++i)
		key(up);
	for (int i = 0; i < MOST && !selected(name); ++i)
		key(down);
	CHECK(selected(name));
}
static void __cdecl GameExecute() {}
static std::string added_text;
static void __cdecl GameAddText(const char* text) { added_text += text; }
static int key_saw_demo = -1;
static bool console_open = false, tells_game = true;
static void __cdecl GameKey(int key, int down)
{
	// The engine ignores a key that it already knows as held down. Only for the mouse here, because the tests don't always
	// let go of the others.
	static std::map<int, bool> held;
	const bool repeated = down && held[key] && key >= K_MOUSE1 && key < K_MOUSE1 + 5;
	held[key] = down != 0;
	if (repeated)
		return;
	key_saw_demo = demo_playing;
	if (!console_open && tells_game)
		Detour<int __cdecl(int, int, const char*)>("client:HUD_Key_Event")(down, key, key == 'w' ? "+forward" : key == 'd' ? "+moveright" : "");
	if (key == '`' && down)
		console_open = !console_open;
}
static int game_key = 0; // The last one that the game got.
static int __cdecl GameClientKey(int down, int key, const char*) { game_key = down ? key : game_key; return 1; }
static int mouse_x = 0, mouse_y = 0;
namespace camera
{
	bool MovePointer(int, int, int& x, int& y)
	{
		x = std::exchange(mouse_x, 0);
		y = std::exchange(mouse_y, 0);
		return true;
	}
}
static std::vector<uint8_t> FilterCode()
{
	std::vector<uint8_t> code(700, 0x90);
	const auto put = [&](size_t at, const void* address) {
		const auto value = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(address));
		std::memcpy(&code[at], &value, 4);
	};
	put(3, &engine.params);
	put(21, &engine.other_time);
	put(50, &engine.time);
	put(77, &engine.time);
	return code;
}

// Turns by 5 degrees each time, and the player holds the keys below.
static usercmd_t keys;
static bool game_turns = true;
static const float* game_turns_by = nullptr;
// The mouse look of the game, which turns off with -mlook.
static struct { int down[2], state; } mouse_look = { {}, 4 };
static void* __cdecl GameFindKey(const char* name) { return std::string(name) == "in_mlook" ? &mouse_look : nullptr; }
// How far the mouse moved while +strafe is held.
static float strafe_mouse[2];
static void __cdecl GameCreateMove(float, usercmd_t* cmd, int active)
{
	if (active && game_turns)
		fake.angles[1] += 5;
	for (int i = mouse_look.state & 1 ? 0 : 1; active && game_turns_by && i < 2; ++i)
		fake.angles[i] += game_turns_by[i];
	*cmd = keys;
	cmd->sidemove += game_cvars[12].value * strafe_mouse[0];
	cmd->forwardmove -= game_cvars[13].value * strafe_mouse[1];
	strafe_mouse[0] = strafe_mouse[1] = 0;
	for (int i = 0; i < 3; ++i)
		cmd->viewangles[i] = fake.angles[i];
}

static void GameMessageBegin(int destination, int, const float*, edict_t*) { fake.destination = destination; }

static std::vector<std::string> heard;
static void GameEmitSound(edict_t*, int, const char* name, float, float, int, int) { heard.push_back(std::string("near ") + name); }
static void GameEmitAmbient(edict_t*, float*, const char* name, float, float, int, int) { heard.push_back(std::string("ambient ") + name); }
static std::vector<std::vector<unsigned char>> demo_data;
static void GameWriteBuffer(int size, unsigned char* data) { demo_data.emplace_back(data, data + size); }
static void __cdecl GameReadBuffer(int, unsigned char*) { heard.push_back("other data"); }
static void __cdecl GameStartSound(int, int, void*, float*, float, float, int, int) {}
// Not empty, because Windows builds can merge functions that do the same.
static void GamePlayEvent(int, float*, int, const char*, float, float, int, int) { heard.push_back("event"); }
static void GameStopEvent(int, int, const char*) { heard.push_back("stop"); }

static std::vector<uint8_t> MakeWave(int rate, int channels, int bits, const std::vector<int>& samples, int loop = -1)
{
	std::vector<uint8_t> out;
	const auto text = [&](const char* value) { out.insert(out.end(), value, value + 4); };
	const auto number = [&](int value, int size) { for (int i = 0; i < size; ++i) out.push_back(static_cast<uint8_t>(value >> (8 * i))); };
	text("RIFF"); number(0, 4); text("WAVE");
	text("fmt "); number(16, 4); number(1, 2); number(channels, 2); number(rate, 4);
	number(rate * channels * bits / 8, 4); number(channels * bits / 8, 2); number(bits, 2);
	if (loop >= 0) {
		text("cue "); number(28, 4); number(1, 4); number(1, 4); number(0, 4); text("data"); number(0, 4); number(0, 4); number(loop, 4);
	}
	text("data"); number(static_cast<int>(samples.size()) * bits / 8, 4);
	for (const auto sample : samples)
		number(sample, bits / 8);
	return out;
}

// What draw_labels() does in the tests: it asks where a point ahead of the second camera is on the screen.
static std::vector<std::pair<int, std::array<float, 2>>> labels;
static int (*world_to_screen)(float*, float*);
static int GameWorldToScreen(float*, float*) { return 7; }
static void BXT_CALL DrawLabels(bxt_plugin*)
{
	float world[] = { 170, 0, 0 }, screen[3] = {};
	const int behind = world_to_screen(world, screen);
	labels.push_back({ behind, { screen[0], screen[1] } });
}

static std::map<std::string, std::pair<int, int>> text_places; // Where each one was drawn the last time.

// The drawing tools and the pointer that all menus share, from API 11.
static struct
{
	std::string text, calls;
	std::map<std::string, std::pair<float, float>> places; // Where each text was drawn the last time.
	std::map<std::string, std::pair<float, float>> first; // And first in this frame, which is in the menu itself.
	bool shows = false;
	int shown = 0, frames = 0;
	float x = 0, y = 0, width = 1280, height = 720;
	bool bar = false, refused = false;
	int bar_opens = 0, bar_closes = 0;
	float top = 0;
	bool down = false, kept = false; // The key for BXT_EVENT_KEY.
} shared;

static void Record(const char* what, float x, float y, float width, float height, const float* color, float extra)
{
	char line[200];
	std::snprintf(line, sizeof(line), "%s %g %g %g %g %g %g %g %g %g", what, x, y, width, height, color[0], color[1], color[2], color[3], extra);
	shared.calls += line;
}

static void AddSharedMenus(bxt_api& api)
{
	api.keys_off = [](bxt_plugin*) { return 0; };
	api.hud_hidden = [](bxt_plugin*) { return 0; };
	api.draw_labels = [](bxt_plugin*) {};
	api.menu_look = [](bxt_plugin*, bxt_menu_look* out, size_t) {
		bxt_menu_look look = { shared.width, shared.height, 1, 13, 26, 1,
			{ 1, 176 / 255.0f, 26 / 255.0f, 1 }, { 16 / 255.0f, 17 / 255.0f, 20 / 255.0f, 0.96f }, { 35 / 255.0f, 38 / 255.0f, 43 / 255.0f, 1 },
			{ 48 / 255.0f, 52 / 255.0f, 58 / 255.0f, 1 }, { 244 / 255.0f, 244 / 255.0f, 242 / 255.0f, 1 }, { 190 / 255.0f, 196 / 255.0f, 203 / 255.0f, 1 },
			{ 86 / 255.0f, 91 / 255.0f, 97 / 255.0f, 1 }, { 53 / 255.0f, 56 / 255.0f, 61 / 255.0f, 1 }, { 1, 148 / 255.0f, 139 / 255.0f, 1 } };
		look.top = shared.top;
		*out = look;
	};
	api.menu_open = [](bxt_plugin*, int open) {
		shared.bar = open != 0;
		++(open ? shared.bar_opens : shared.bar_closes);
		return 1;
	};
	api.menu_begin = [](bxt_plugin*) { shared.calls.clear(); shared.text.clear(); shared.first.clear(); return 1; };
	api.menu_end = [](bxt_plugin*) { ++shared.frames; };
	api.menu_fill = [](bxt_plugin*, float x, float y, float w, float h, const float* color, float radius) {
		Record("fill", x, y, w, h, color, radius);
		shared.calls += "\n";
	};
	api.menu_border = [](bxt_plugin*, float x, float y, float w, float h, const float* color, float radius) {
		Record("border", x, y, w, h, color, radius);
		shared.calls += "\n";
	};
	api.menu_text = [](bxt_plugin*, float x, float y, float w, float h, const char* text, const float* color, bxt_font font, bxt_align) {
		shared.text += std::string(text) + "\n";
		shared.places[text] = { x, y };
		shared.first.emplace(text, std::pair<float, float>{ x, y });
		Record("text", x, y, w, h, color, static_cast<float>(font));
		shared.calls += std::string(" ") + text + "\n";
	};
	api.menu_text_width = [](bxt_plugin*, const char* text, bxt_font) { return 6.5f * std::strlen(text); };
	api.menu_circle = [](bxt_plugin*, float x, float y, float diameter, const float* color) {
		Record("circle", x, y, diameter, diameter, color, 0);
		shared.calls += "\n";
	};
	api.menu_icon = [](bxt_plugin*, float x, float y, float w, float h, bxt_icon icon, const float* color) {
		Record("icon", x, y, w, h, color, static_cast<float>(icon));
		shared.calls += "\n";
	};
	api.mouse_show = [](bxt_plugin*, float) {
		if (shared.refused)
			return 0;
		if (!std::exchange(shared.shows, true)) {
			shared.x = shared.width / 2;
			shared.y = shared.height / 2;
		}
		++shared.shown;
		return 1;
	};
	api.mouse_hide = [](bxt_plugin*) { shared.shows = false; };
	api.key_down = [](bxt_plugin*) { return shared.down ? 1 : 0; };
	api.keep_key = [](bxt_plugin*) { shared.kept = true; };
	api.menu_mouse = [](bxt_plugin*, float* x, float* y) {
		*x = shared.x;
		*y = shared.y;
		return shared.shows ? 1 : 0;
	};
}

static bxt_api MakeApi()
{
	bxt_api api{};
	api.version = 3;
	AddSharedMenus(api);
	api.print = [](bxt_plugin*, const char* text) { fake.console += text; };
	api.on = [](bxt_plugin*, bxt_event event, bxt_event_fn function, void*) { fake.events[event] = function; };
	api.command = [](bxt_plugin*, const char* name, bxt_command_fn function, void* user) { fake.commands[name] = function; fake.users[name] = user; return 1; };
	api.cvar = [](bxt_plugin*, const char* name, const char* value) {
		const auto it = fake.cvars.emplace(name, value).first;
		return reinterpret_cast<bxt_cvar*>(&it->second);
	};
	api.cvar_string = [](bxt_plugin*, bxt_cvar* cvar, char* out, size_t size) {
		const auto& value = *reinterpret_cast<std::string*>(cvar);
		std::snprintf(out, size, "%s", value.c_str());
		return value.size();
	};
	api.cvar_float = [](bxt_plugin*, bxt_cvar* cvar) { return std::strtof(reinterpret_cast<std::string*>(cvar)->c_str(), nullptr); };
	api.cvar_set = [](bxt_plugin*, bxt_cvar* cvar, const char* value) { *reinterpret_cast<std::string*>(cvar) = value; };
	api.draw_text = [](bxt_plugin*, int x, int y, const char* text, const float* color) {
		fake.drawn += text;
		text_places[text] = { x, y };
		// Headers in lists have this color too, right after the line along their side. If they're selected, there's a wide
		// rectangle in between.
		if (color && color[1] > 0.68f && color[1] < 0.7f && fake_drawing.last_width != 3)
			fake.selected += "|" + std::string(text) + "|";
		return x;
	};
	api.draw_mode = [](bxt_plugin*, bxt_render_mode) {};
	api.draw_color = [](bxt_plugin*, const float*) {};
	api.draw_line_width = [](bxt_plugin*, float) {};
	api.draw_vertices = [](bxt_plugin*, bxt_primitive, const float* vertices, size_t count) { fake.lines.emplace_back(vertices, vertices + 3 * count); };
	api.screen = [](bxt_plugin*, bxt_screen* out) { *out = { 640, 480, 16 }; };
	api.get_interface = [](bxt_plugin*, const char* name_) -> void* {
		const std::string name(name_);
		if (name == "cl_enginefuncs") return &fake.client;
		if (name == "enginefuncs") return &fake.server;
		if (name == "globals") return &fake.globals;
		if (name == "edicts") return fake.edicts.data();
		if (name == "player") return &fake.edicts[1];
		if (name == "engine:host_frametime") return &frame_time;
		if (name == "engine:demoplayback") return &demo_playing;
		if (name == "engine:scr_fov_value") return &fake.fov;
		if (name == "engine:cvar_vars") return &first_cvar;
		return nullptr;
	};
	// Like the code that adds the command stopsound.
	api.find_pattern = [](bxt_plugin*, const char*, const char* pattern) -> void* {
		const auto name = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(stop_name));
		const std::string text(pattern);
		if (text.find("00 73 74 6F 70") == 0)
			return stop_name - 1;
		unsigned bytes[4];
		if (std::sscanf(pattern, "68 ?? ?? ?? ?? 68 %x %x %x %x E8", &bytes[0], &bytes[1], &bytes[2], &bytes[3]) != 4
			|| (bytes[0] | bytes[1] << 8 | bytes[2] << 16 | bytes[3] << 24) != name)
			return nullptr;
		const auto function = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(GameStopSounds));
		std::memcpy(stop_code + 1, &function, sizeof(function));
		found_code = true;
		return stop_code;
	};
	// The parameters are the only thing in the engine here.
	api.module = [](bxt_plugin*, const char*, size_t* size) -> void* {
		// The fake functions can be anywhere.
		if (found_code) {
			found_code = false;
			*size = SIZE_MAX;
			return nullptr;
		}
		*size = sizeof(engine);
		return &engine;
	};
	api.symbol = [](bxt_plugin*, const char*, const char* name) -> void* {
		if (std::string(name) == "HUD_TempEntUpdate") return reinterpret_cast<void*>(GameEffects);
		if (std::string(name) == "Demo_ReadBuffer") return reinterpret_cast<void*>(GameReadBuffer);
		if (std::string(name) == "KB_Find") return reinterpret_cast<void*>(GameFindKey);
		if (std::string(name) == "CL_CreateMove") return reinterpret_cast<void*>(GameCreateMove);
		return nullptr;
	};
	api.hook = [](bxt_plugin*, void* target, void* detour, void** original) {
		++fake.hook_count;
		*original = target;
		fake.hooks[target] = detour;
		return 1;
	};
	api.unhook = [](bxt_plugin*, void* target) { return static_cast<int>(fake.hooks.erase(target)); };
	api.read_memory = [](bxt_plugin*, const void* address, void* out, size_t size) { std::memcpy(out, address, size); return 1; };
	api.hook_bxt = [](bxt_plugin*, const char* name, void* detour, void** next) {
		fake.detours[name] = detour;
		*next = fake.functions[name];
		return 1;
	};
	api.run = [](bxt_plugin*, const char* command) { fake.ran = command; };
	api.game_function = [](bxt_plugin*, const char* name) -> void* {
		static auto code = FilterCode();
		return std::string(name) == "engine:Host_FilterTime" ? code.data() : fake.functions[name];
	};
	return api;
}

static enum { ALL_VIEWS, ALWAYS_ONE } engine_views;
static float demo_origin; // The player's view in the demo.
static int views;
static bool draw_hud;

// Some engines don't keep the parameters after the views.
static bool params_on_stack;
static int triangle_calls = 1;
static std::vector<float> drawn_origins;
static int camera_viewport[4];
static std::vector<std::array<int, 4>> viewports; // Of every view in the frame.

static void RunHudEvent()
{
	const auto event = fake.events.find(BXT_EVENT_HUD);
	if (event != fake.events.end())
		event->second(nullptr, "", nullptr);
}

static void GameRenderView()
{
	ref_params_t local = params;
	local.nextView = local.onlyClientDraw = 0;
	auto& used = params_on_stack ? local : params;
	do {
		Detour<void __cdecl(ref_params_t*)>("client:V_CalcRefdef")(&used);
		// The engine replaces the first view with the one in the demo.
		if (views == 0 && demo_playing) {
			used.vieworg[0] = demo_origin;
			used.nextView = 0;
		}
		drawn_origins.push_back(used.vieworg[0]);
		viewports.push_back({ used.viewport[0], used.viewport[1], used.viewport[2], used.viewport[3] });
		if (views == 1)
			std::copy(used.viewport, used.viewport + 4, camera_viewport);
		if (!used.onlyClientDraw) {
			Detour<void __cdecl()>("engine:R_SetFrustum")();
			Detour<void __cdecl()>("engine:R_DrawViewModel")();
			Detour<void __cdecl()>("engine:R_DrawParticles")();
		}
		// Empty functions can be the same one, so this is also called earlier.
		for (int i = 0; i < triangle_calls; ++i)
			Detour<void __cdecl()>("client:HUD_DrawTransparentTriangles")();
		Detour<int __cdecl()>("engine:V_FadeAlpha")();
		++views;
	} while (used.nextView && views < 10 && engine_views != ALWAYS_ONE);
}

static void __cdecl GameUpdateScreen()
{
	fake.visible.clear();
	params.viewport[0] = params.viewport[1] = 0;
	params.viewport[2] = 640;
	params.viewport[3] = 480;
	views = 0;
	drawn_origins.clear();
	viewports.clear();
	GameRenderView();
	if (draw_hud) {
		Detour<void __cdecl(float, int)>("client:HUD_Redraw")(0, 0);
	}
}

// Draws a frame like the engine, and returns how many views it had.
static int DrawFrame(bool hud = true)
{
	Detour<void __cdecl(double)>("client:HUD_Frame")(0);
	if (triangle_calls > 1)
		Detour<void __cdecl()>("client:HUD_DrawTransparentTriangles")();
	draw_hud = hud;
	GameUpdateScreen();
	fake.events[BXT_EVENT_FRAME](nullptr, "", nullptr);
	return views;
}

// Most tests are for the menu with everything in it, and with the mouse and all keys while it's open.
static const char* const WHOLE_MENU_KEYS = "pointer=NONE scroll=ALT";
static std::map<std::string, std::string> first_cvars; // What a new player has.
static void UseWholeMenu()
{
	fake.cvars["bxt_camera_menu_simple"] = "0";
	fake.cvars["bxt_camera_menu_keys"] = WHOLE_MENU_KEYS;
	fake.cvars["bxt_camera_buttons_position"] = fake.cvars["bxt_camera_controls_position"] = "";
	fake.cvars["bxt_camera_buttons_layout"] = "0";
	fake.cvars["bxt_camera_buttons_columns"] = fake.cvars["bxt_camera_controls_columns"] = "4";
}

static void TestPlugin()
{
	const auto add = [](const char* name, auto function) { fake.functions[name] = reinterpret_cast<void*>(function); };
	add("client:V_CalcRefdef", GameCalcRefdef);
	add("client:CL_IsThirdPerson", GameZero);
	add("client:HUD_Init", GameNothing);
	add("client:HUD_Shutdown", GameNothing);
	add("client:HUD_VidInit", GameNothing);
	add("client:HUD_Redraw", GameRedraw);
	add("client:HUD_Frame", GameFrame);
	add("engine:DrawCrosshair", GameCrosshair);
	add("client:HUD_DrawTransparentTriangles", GameTriangles);
	add("client:HUD_AddEntity", GameAddEntity);
	add("engine:V_FadeAlpha", GameFade);
	add("engine:R_DrawViewModel", GameWeapon);
	add("engine:R_PreDrawViewModel", GameWeapon);
	add("engine:R_DrawParticles", GameParticles);
	add("engine:R_SetFrustum", GameFrustum);
	add("server:AddToFullPack", GameAddToFullPack);

	fake.model.numleafs = 20;
	for (auto& entity : fake.entities)
		entity.model = &fake.model;
	fake.entities[7].index = 7;
	fake.client.pfnGetLevelName = []() -> const char* { return fake.level.c_str(); };
	fake.client.GetLocalPlayer = [] { return &fake.entities[1]; };
	fake.client.GetViewModel = [] { return &fake.entities[2]; };
	fake.client.GetEntityByIndex = [](int index) { return &fake.entities[index]; };
	fake.client.CL_CreateVisibleEntity = [](int, cl_entity_t* entity) { fake.visible.push_back(entity); return 1; };
	fake.demo.IsPlayingback = [] { return demo_playing; };
	fake.client.GetClientTime = [] { return static_cast<float>(client_time); };
	fake.demo.IsRecording = [] { return static_cast<int>(fake.recording_demo); };
	fake.server.pfnMessageBegin = GameMessageBegin;
	fake.server.pfnEmitSound = GameEmitSound;
	fake.server.pfnEmitAmbientSound = GameEmitAmbient;
	fake.demo.WriteBuffer = GameWriteBuffer;
	static event_api_t event_api{};
	event_api.EV_PlaySound = GamePlayEvent;
	event_api.EV_StopSound = GameStopEvent;
	fake.client.pEventAPI = &event_api;
	fake.client.COM_LoadFile = [](char* path, int, int* size) -> byte* {
		if (std::string(path) != "sound/test/beep.wav" && std::string(path) != "sound/test/fvox/beep.wav")
			return nullptr;
		const auto wave = MakeWave(22050, 1, 16, std::vector<int>(5000, 10000));
		*size = static_cast<int>(wave.size());
		const auto data = new byte[wave.size()];
		std::copy(wave.begin(), wave.end(), data);
		return data;
	};
	fake.client.Con_IsVisible = [] { return static_cast<int>(console_open); };
	fake.client.pfnDrawConsoleStringLen = [](const char* text, int* length, int* height) {
		*length = static_cast<int>(std::strlen(text)) * 7;
		*height = 16;
	};	fake.client.GetWindowCenterX = fake.client.GetWindowCenterY = [] { return 100; };
	fake.client.Key_LookupBinding = [](const char* command) -> const char* { return std::string(command) == "+forward" ? "w" : nullptr; };
	fake.client.pfnGetGameDirectory = []() -> const char* { return "demos for the tests"; };
	fake.client.IsSpectateOnly = [] { return 0; };
	fake.client.COM_FreeFile = [](void* data) { delete[] static_cast<byte*>(data); };
	add("engine:S_StartDynamicSound", GameStartSound);
	add("engine:Host_FilterTime", GameFilterTime);
	add("engine:Cbuf_Execute", GameExecute);
	add("engine:Cbuf_AddText", GameAddText);
	add("engine:Key_Event", GameKey);
	add("client:HUD_Key_Event", GameClientKey);
	fake.client.pDemoAPI = &fake.demo;
	fake.globals.maxEntities = 20;
	fake.server.pfnSetFatPVS = [](float*) { std::fill(player_pvs, player_pvs + 4, static_cast<unsigned char>(0xff)); return player_pvs; };
	fake.server.pfnCheckVisibility = [](const edict_t*, unsigned char*) { return 1; };

	auto old = MakeApi();
	old.version = 2;
	CHECK(!bxt_plugin_main(&old, nullptr) && Printed("needs a newer version"));
	static auto api = MakeApi();
	CHECK(bxt_plugin_main(&api, nullptr));
	CHECK(fake.detours.size() == 22);
	first_cvars = fake.cvars;
	// Most tests are older than these defaults.
	for (const auto& one : std::map<std::string, std::string>{ { "size", "0.3" }, { "crosshair", "1" }, { "speed", "1" }, { "select_time", "0" }, { "cones_long", "0" },
			{ "ray", "0" }, { "path_show_in_picture", "0" }, { "follow_height", "40" }, { "follow_stop", "0" }, { "default_select_time", "0" },
			{ "default_height", "40" }, { "default_stop", "0" }, { "menu_simple", "1" }, { "record_fps", "60" },
			{ "record_hud", "1" }, { "record_quality", "0" }, { "record_ffmpeg", "0" } }) {
		CHECK(first_cvars.at("bxt_camera_" + one.first) != one.second);
		fake.cvars["bxt_camera_" + one.first] = one.second;
	}
	// The other tests are for players who are done with it.
	fake.cvars["bxt_camera_guide_step"] = "-1";
	UseWholeMenu();

	// Nothing changes without a camera.
	CHECK(DrawFrame() == 1 && weapons == 1 && particles == 1 && triangles == 1 && seen_fov == 90);
	CHECK(fake.hook_count == 6);
	Detour<void __cdecl()>("client:HUD_Init")();
	CHECK(fake.hook_count == 9 && fake.hooks.size() == 6);
	DrawFrame();
	CHECK(fake.hook_count == 9);

	// A game that doesn't have everything.
	const auto frustum = std::exchange(fake.functions["engine:R_SetFrustum"], nullptr);
	fake.cvars["bxt_camera_fov"] = "45";
	Command("bxt_camera_place");
	CHECK(Printed("engine:R_SetFrustum wasn't found in this game, so bxt_camera_fov doesn't work."));
	CHECK(!Printed("couldn't be hooked"));
	fake.functions["engine:R_SetFrustum"] = frustum;
	Command("bxt_camera_remove");
	fake.console.clear();
	Command("bxt_camera_place");
	CHECK(Printed("bxt_camera_set 11.00 0.00 0.00 0.00 22.00"));
	CHECK(!Printed("wasn't found")); // Only said once.
	DrawFrame();
	weapons = particles = triangles = 0;
	CHECK(DrawFrame() == 3);
	CHECK(weapons == 1 && particles == 2 && triangles == 2);
	CHECK(seen_fov == 45 && fake.fov == 90);
	CHECK(fake.visible.size() == 1 && fake.visible[0] == &fake.entities[1]);
	CHECK(fake.entities[2].model == &fake.model);
	CHECK(params.vieworg[0] == 11);
	CHECK(!gl_scissor);

	// The camera's view on the whole screen.
	fake.console.clear();
	Command("bxt_camera_switch");
	CHECK(Printed("bxt_camera_switch again"));
	DrawFrame();
	CHECK(DrawFrame() == 3 && camera_viewport[0] == 0 && camera_viewport[1] == 0 && camera_viewport[2] == 640 && camera_viewport[3] == 480);
	CHECK(params.vieworg[0] == 11 && !gl_scissor);
	Command("bxt_camera_switch");
	DrawFrame();
	CHECK(DrawFrame() == 3 && camera_viewport[2] < 640);

	// Two cameras split the screen, each with its own place, and the player's view is under them.
	Command("bxt_camera_add", { "second" });
	Command("bxt_camera_set", { "70", "0", "0", "0", "0" });
	Command("bxt_camera_grid");
	static triangleapi_s triangle_api{};
	triangle_api.WorldToScreen = GameWorldToScreen;
	fake.client.pTriAPI = &triangle_api;
	DrawFrame();
	CHECK(DrawFrame() == 4);
	// From API 8, the labels of other plugins are drawn once for every view, where that one sees their place.
	world_to_screen = reinterpret_cast<decltype(world_to_screen)>(fake.hooks.at(reinterpret_cast<void*>(GameWorldToScreen)));
	api.version = 8;
	api.draw_labels = DrawLabels;
	labels.clear();
	DrawFrame();
	CHECK(labels.size() == 2);
	// The second camera looks right at it, so it's in the middle of its view.
	CHECK(labels.size() == 2 && labels[1].first == 0 && std::abs(labels[1].second[0] - 0.5f) < 0.01f && std::abs(labels[1].second[1]) < 0.01f);
	// The player's own ones have no place in the grid.
	float ahead[] = { 170, 0, 0 }, screen[3] = {};
	CHECK(world_to_screen(ahead, screen) == 1);
	// Over the whole screen, the HUD itself already uses the camera.
	Command("bxt_camera_grid");
	Command("bxt_camera_switch");
	DrawFrame();
	labels.clear();
	DrawFrame();
	CHECK(labels.empty());
	CHECK(world_to_screen(ahead, screen) == 0 && std::abs(screen[0]) < 0.01f && std::abs(screen[1]) < 0.01f);
	Command("bxt_camera_switch");
	// In the corner, they're drawn into the picture.
	DrawFrame();
	labels.clear();
	DrawFrame();
	CHECK(labels.size() == 1 && world_to_screen(ahead, screen) == 7);
	api.version = 3;
	Command("bxt_camera_grid");
	DrawFrame();
	CHECK(DrawFrame() == 4);
	using Rectangle = std::array<int, 4>;
	CHECK((viewports[1] == Rectangle{ 1, 121, 318, 238 } && viewports[2] == Rectangle{ 321, 121, 318, 238 } && viewports[3] == Rectangle{ 0, 0, 640, 480 }));
	CHECK(drawn_origins[1] == 11 && drawn_origins[2] == 70 && params.vieworg[0] == 11 && !gl_scissor);
	fake.drawn.clear();
	DrawFrame();
	CHECK(fake.drawn.find("second") != std::string::npos);
	// Another selected one doesn't change which is where.
	Command("bxt_camera_previous");
	DrawFrame();
	CHECK(DrawFrame() == 4 && drawn_origins[1] == 11 && drawn_origins[2] == 70);
	// A video of the camera is the selected one in the whole window, and the screen still has the grid.
	Command("bxt_camera_record", { "grid" });
	CHECK(Printed("Recording the camera's view."));
	params.frametime = 0.1f;
	fake_video.steps.clear();
	CHECK(DrawFrame() == 5);
	CHECK((viewports[1] == Rectangle{ 0, 0, 640, 480 } && viewports[2] == Rectangle{ 1, 121, 318, 238 }));
	CHECK((fake_video.steps == std::vector<std::string>{ "save", "take", "hud" }));
	Command("bxt_camera_record");
	// Only the ones that are meant to be in it.
	fake.cvars["bxt_camera_in_grid"] = "0";
	DrawFrame();
	// One view alone isn't a grid, so the player sees the game with the picture in the corner. It has the labels of other plugins too.
	CHECK(DrawFrame() == 3 && camera_viewport[2] < 640);
	api.version = 8;
	labels.clear();
	DrawFrame();
	CHECK(labels.size() == 1 && world_to_screen(ahead, screen) == 7);
	api.version = 3;
	Command("bxt_camera_grid");
	fake.console.clear();
	Command("bxt_camera_grid");
	CHECK(Printed("it needs two cameras of this map"));
	fake.cvars["bxt_camera_in_grid"] = "1";
	DrawFrame();
	CHECK(DrawFrame() == 4);
	// From the grid to the selected camera on the whole screen, and then to the game.
	Command("bxt_camera_switch");
	DrawFrame();
	CHECK(DrawFrame() == 3 && camera_viewport[2] == 640 && fake.cvars["bxt_camera_show_grid"] == "0");
	// After the grid it's the game again, and not that camera.
	Command("bxt_camera_grid");
	DrawFrame();
	CHECK(DrawFrame() == 4);
	Command("bxt_camera_grid");
	DrawFrame();
	CHECK(DrawFrame() == 3 && camera_viewport[2] < 640);
	Command("bxt_camera_next");
	Command("bxt_camera_remove");
	DrawFrame();
	fake.drawn.clear();

	// Entity 7 is only for the camera, and the player's set doesn't change.
	const auto send = Detour<int __cdecl(entity_state_t*, int, edict_t*, edict_t*, int, int, unsigned char*)>("server:AddToFullPack");
	CHECK(send(nullptr, 1, nullptr, &fake.edicts[1], 0, 1, player_pvs) == 1);
	CHECK(send(nullptr, 7, nullptr, &fake.edicts[2], 0, 0, player_pvs) == 0);
	CHECK(send(nullptr, 7, nullptr, &fake.edicts[1], 0, 0, player_pvs) == 1);
	CHECK(player_pvs[0] == 0);
	const auto add_entity = Detour<int __cdecl(int, cl_entity_t*, char*)>("client:HUD_AddEntity");
	fake.entities[3].index = 3;
	CHECK(add_entity(ET_NORMAL, &fake.entities[3], nullptr) == 1);
	CHECK(add_entity(ET_NORMAL, &fake.entities[7], nullptr) == 0);

	// The engine doesn't accept this effect for the player.
	const auto update = reinterpret_cast<decltype(&GameEffects)>(fake.hooks[reinterpret_cast<void*>(GameEffects)]);
	const auto reject = [](cl_entity_t*) { return 0; };
	update(0, 0, 0, nullptr, nullptr, reject, nullptr);
	CHECK(seen_effects == 1);
	DrawFrame();
	CHECK(fake.visible.size() == 3 && fake.visible[0] == &fake.entities[7] && fake.visible[1] == &fake.entities[9]);
	fake.cvars["bxt_camera_far_effects"] = "0";
	DrawFrame();
	update(0, 0, 0, nullptr, nullptr, reject, nullptr);
	CHECK(seen_effects == 1);

	// Wrong values don't break anything.
	for (const auto size : { "nan", "0", "-1", "99", "", "inf" }) {
		fake.cvars["bxt_camera_size"] = size;
		fake.cvars["bxt_camera_position"] = "bottomright";
		DrawFrame();
		CHECK(DrawFrame() == 3);
	}
	for (const auto& args : std::vector<std::vector<const char*>>{ { "1", "x", "3" }, { "nan", "1", "3", "0", "0" }, { "1", "2", "3", "4", "5x" } }) {
		fake.console.clear();
		Command("bxt_camera_set", args);
		CHECK(Printed("Usage: bxt_camera_set"));
	}

	// It belongs to one map.
	fake.level = "maps/c1a1.bsp";
	DrawFrame();
	CHECK(DrawFrame() == 1);
	fake.level = "maps/c1a0.bsp";
	DrawFrame();
	CHECK(DrawFrame() == 3);
	fake.cvars["bxt_camera"] = "0";
	DrawFrame();
	CHECK(DrawFrame() == 1);
	fake.cvars["bxt_camera"] = "1";
	Command("bxt_camera_remove");
	DrawFrame();
	CHECK(DrawFrame() == 1);
	fake.level = "";
	fake.console.clear();
	Command("bxt_camera_place");
	CHECK(Printed("Load a map first."));

	// After it's unloaded, the engine draws the player's view again.
	fake.level = "maps/c1a0.bsp";
	Command("bxt_camera_set", { "-5", "6.5", "7", "0", "180" });
	CHECK(Printed("bxt_camera_set -5.00 6.50 7.00 0.00 180.00"));
	DrawFrame();
	CHECK(DrawFrame(false) == 3 && params.onlyClientDraw);
	fake.events[BXT_EVENT_UNLOAD](nullptr, "", nullptr);
	CHECK(!params.onlyClientDraw && !params.nextView);
}

static void TestZoom()
{
	auto& fov = fake.cvars["bxt_camera_fov"];
	fov = "90";
	Command("bxt_camera_zoom_out");
	CHECK(fov == "95");
	Command("bxt_camera_zoom_in");
	CHECK(fov == "90");
	fake.cvars["bxt_camera_fov_step"] = "1000";
	Command("bxt_camera_zoom_out");
	CHECK(fov == "150");
	Command("bxt_camera_zoom_in");
	CHECK(fov == "10");
	fake.cvars["bxt_camera_fov_step"] = "nan";
	Command("bxt_camera_zoom_out");
	CHECK(fov == "10.1");
	fake.cvars["bxt_camera_fov_step"] = "5";
	fov = "90";
}

static void TestControl()
{
	fake.client.GetViewAngles = [](float* out) { std::copy(fake.angles, fake.angles + 3, out); };
	fake.client.SetViewAngles = [](float* in) { std::copy(in, in + 3, fake.angles); };
	const auto move = reinterpret_cast<decltype(&GameCreateMove)>(fake.hooks[reinterpret_cast<void*>(GameCreateMove)]);
	const auto camera_at = [](const char* place) {
		fake.console.clear();
		Command("bxt_camera_control");
		const bool at = Printed(place);
		Command("bxt_camera_control");
		return at;
	};
	usercmd_t cmd;

	Command("bxt_camera_remove");
	fake.console.clear();
	Command("bxt_camera_control");
	CHECK(Printed("There's no camera on this map"));

	keys = {};
	keys.forwardmove = 100;
	keys.sidemove = 50;
	keys.buttons = IN_ATTACK | IN_DUCK;
	keys.impulse = 100;
	keys.weaponselect = 2;
	move(0.1f, &cmd, 1);
	CHECK(cmd.forwardmove == 100 && cmd.buttons == (IN_ATTACK | IN_DUCK) && fake.angles[1] == 25);

	Command("bxt_camera_set", { "0", "0", "0", "0", "-5" });
	DrawFrame();
	CHECK(fake.drawn.empty());
	Command("bxt_camera_control");
	DrawFrame();
	CHECK(fake.drawn == "Controlling the camera");

	// The camera turns to 0 and goes forward and right, and the player only keeps ducking.
	keys.buttons = IN_ATTACK;
	move(0.1f, &cmd, 1);
	CHECK(fake.angles[0] == 10 && fake.angles[1] == 25);
	CHECK(cmd.forwardmove == 0 && cmd.sidemove == 0 && cmd.buttons == IN_DUCK && !cmd.impulse && !cmd.weaponselect);
	CHECK(cmd.viewangles[0] == 10 && cmd.viewangles[1] == 25);
	CHECK(camera_at("bxt_camera_set 10.00 -5.00 0.00 0.00 0.00"));

	// With +strafe, the game walks with the mouse, but the camera still turns.
	game_turns = false;
	const auto old_setting = fake.client.pfnGetCvarFloat;
	fake.client.pfnGetCvarFloat = [](char* name) { return std::string(name) == "m_yaw" ? 0.022f : std::string(name) == "m_pitch" ? 0.02f : 3.0f; };
	Command("bxt_camera_set", { "0", "0", "0", "0", "0" });
	keys = {};
	keys.forwardmove = 100;
	strafe_mouse[0] = -500;
	strafe_mouse[1] = 200;
	move(0.1f, &cmd, 1);
	CHECK(std::abs(game_cvars[12].value - 0.8f) < 0.0001f && game_cvars[13].value == 1);
	CHECK(camera_at("bxt_camera_set 9.79 1.90 -0.70 4.00 11.00"));
	strafe_mouse[0] = 0.4f;
	move(0, &cmd, 1);
	CHECK(camera_at("bxt_camera_set 9.79 1.90 -0.70 4.00 10.99"));
	fake.client.pfnGetCvarFloat = old_setting;
	game_turns = true;
	Command("bxt_camera_set", { "10", "-5", "0", "0", "0" });

	// Up, and a long frame counts as a short one.
	keys = {};
	keys.buttons = IN_JUMP;
	move(5, &cmd, 1);
	CHECK(cmd.buttons == IN_DUCK);
	CHECK(camera_at("bxt_camera_set 10.00 -5.00 32.00 0.00 5.00"));
	// Not in the menu.
	move(0.1f, &cmd, 0);
	CHECK(camera_at("bxt_camera_set 10.00 -5.00 32.00 0.00 5.00"));

	// It stops together with the picture, and after loading a save.
	fake.cvars["bxt_camera"] = "0";
	DrawFrame();
	move(0.1f, &cmd, 1);
	CHECK(cmd.buttons == IN_JUMP);
	Command("bxt_camera_control");
	move(0.1f, &cmd, 1);
	CHECK(cmd.buttons == IN_JUMP);
	fake.cvars["bxt_camera"] = "1";
	Command("bxt_camera_control");
	move(0.1f, &cmd, 1);
	CHECK(cmd.buttons == 0);
	Detour<void __cdecl()>("client:HUD_VidInit")();
	move(0.1f, &cmd, 1);
	CHECK(cmd.buttons == IN_JUMP);
}

static void RemoveCameras();

// A monster gets a new place ten times in a second, and its model moves evenly in between.
static void TestDrawnPlace()
{
	model_t model{};
	model.type = mod_studio;
	cl_entity_t entity{};
	entity.model = &model;
	entity.curstate.movetype = MOVETYPE_STEP;
	const auto at = [&](double time) {
		// The place that the server sent last, and the one before that.
		const int step = static_cast<int>(time * 10 + 0.0001);
		entity.curstate.animtime = step / 10.0f;
		entity.latched.prevanimtime = (step - 1) / 10.0f;
		entity.origin[0] = step * 11.0f;
		entity.latched.prevorigin[0] = (step - 1) * 11.0f;
		entity.angles[1] = step % 2 ? 175.0f : -175.0f;
		entity.latched.prevangles[1] = step % 2 ? -175.0f : 175.0f;
		return DrawnPlace(entity, time);
	};
	for (int i = 100; i < 200; ++i) {
		const auto place = at(i / 100.0);
		CHECK(std::abs(place.origin.x - (i / 100.0 - 0.1) * 110) < 0.02);
		CHECK(std::abs(std::remainder(place.angles.y - 180, 360.0)) < 5.01);
	}
	// Others are already in the right place.
	entity.curstate.movetype = MOVETYPE_FLY;
	CHECK(at(1.55).origin.x == 165);
	entity.curstate.movetype = MOVETYPE_STEP;
	model.type = mod_brush;
	CHECK(at(1.55).origin.x == 165);
}

// The player flies one camera of the grid, and the other one goes on following them.
static void TestControlInGrid()
{
	const auto move = reinterpret_cast<decltype(&GameCreateMove)>(fake.hooks[reinterpret_cast<void*>(GameCreateMove)]);
	const auto old_params = params;
	const auto old_keys = keys;
	const auto old_cvars = fake.cvars;
	const float old_angles[] = { fake.angles[0], fake.angles[1], fake.angles[2] };
	usercmd_t cmd;
	RemoveCameras();
	Command("bxt_camera_add", { "follows" });
	Command("bxt_camera_follow", { "player", "behind" });
	fake.cvars["bxt_camera_follow_smooth"] = "0";
	fake.cvars["bxt_camera_size"] = "0.25";
	Command("bxt_camera_add", { "flown" });
	Command("bxt_camera_set", { "500", "0", "0", "0", "0" });
	Command("bxt_camera_grid");
	const auto draw = [] {
		params.frametime = 0.1f;
		for (int i = 0; i < 5; ++i)
			DrawFrame();
		return DrawFrame();
	};
	CHECK(draw() == 4 && drawn_origins[2] == 500);
	const float before = drawn_origins[1];
	Command("bxt_camera_control");
	keys = {};
	keys.forwardmove = 100;
	move(0.1f, &cmd, 1);
	CHECK(cmd.forwardmove == 0);
	params.simorg[0] = view_x += 200;
	fake.drawn.clear();
	CHECK(draw() == 4 && drawn_origins[2] > 505);
	CHECK(std::abs(drawn_origins[1] - before - 200) < 1);
	CHECK(fake.drawn.find("Controlling the camera") != std::string::npos);
	const float flown = drawn_origins[2];
	Command("bxt_camera_control");
	CHECK(draw() == 4 && drawn_origins[2] == flown && std::abs(drawn_origins[1] - before - 200) < 1);
	// One that isn't in the grid is in the corner while it's flown, and then the grid is back.
	Command("bxt_camera_add", { "other" });
	Command("bxt_camera_set", { "900", "0", "0", "0", "0" });
	fake.cvars["bxt_camera_in_grid"] = "0";
	CHECK(draw() == 4 && drawn_origins[2] == flown);
	Command("bxt_camera_control");
	CHECK(draw() == 3 && camera_viewport[2] < 640);
	Command("bxt_camera_control");
	CHECK(draw() == 4);
	fake.cvars["bxt_camera_in_grid"] = "1";
	Command("bxt_camera_grid");
	RemoveCameras();
	params = old_params;
	view_x -= 200;
	keys = old_keys;
	// The plugin has pointers to these, so they have to stay where they are.
	for (const auto& one : old_cvars)
		fake.cvars[one.first] = one.second;
	std::copy(old_angles, old_angles + 3, fake.angles);
	DrawFrame();
	fake.drawn.clear();
}

static void TestCameras()
{
	auto& fov = fake.cvars["bxt_camera_fov"];
	const auto command = [](const char* name, std::vector<const char*> args = {}) {
		fake.console.clear();
		Command(name, args);
	};
	// Where the camera's view was drawn from.
	const auto seen = [] {
		// A change is seen in the next frame.
		DrawFrame();
		fake.drawn.clear(); fake.selected.clear();
		CHECK(DrawFrame() == 3 && drawn_origins.size() == 3);
		return drawn_origins.size() > 1 ? drawn_origins[1] : -1;
	};
	command("bxt_camera_remove");
	command("bxt_camera_remove");
	CHECK(Printed("There's no camera on this map"));
	command("bxt_camera_next");
	CHECK(Printed("There's no camera on this map"));

	fov = "90";
	command("bxt_camera_set", { "100", "0", "0", "0", "170" });
	CHECK(seen() == 100 && fake.drawn.empty());
	command("bxt_camera_next");
	CHECK(Printed("There's only one camera"));
	fov = "50";
	// The new one is where the player looks from.
	command("bxt_camera_add", { "big", "door" });
	CHECK(Printed("Added the camera \"big door\" and selected it."));
	CHECK(seen() == 11 && fake.drawn == "Camera: big door" && seen_fov == 50);
	command("bxt_camera_add", { "BIG DOOR" });
	CHECK(Printed("There's already a camera with the name"));
	command("bxt_camera_add", { "a\"b" });
	CHECK(Printed("Usage: bxt_camera_add"));
	fov = "120";
	CHECK(seen() == 11 && seen_fov == 120);
	command("bxt_camera_add");
	CHECK(Printed("Added the camera \"2\""));
	command("bxt_camera_set", { "300", "0", "0", "0", "-170" });
	CHECK(Printed("Placed the camera \"2\"."));

	// Each has its own field of view, also when it was just changed.
	fov = "30";
	command("bxt_camera_next");
	CHECK(fov == "50" && seen() == 100 && seen_fov == 50 && fake.drawn == "Camera: 1");
	command("bxt_camera_previous");
	CHECK(fov == "30" && seen() == 300);
	command("bxt_camera_select", { "Big Door" });
	CHECK(fov == "120" && seen() == 11 && fake.console.empty());
	// The third one, which has another name.
	command("bxt_camera_select", { "3" });
	CHECK(seen() == 300);
	command("bxt_camera_select", { "4" });
	CHECK(Printed("There's no camera with the name \"4\"") && Printed("2. big door at 11 ") && Printed("field of view 30 (selected)"));
	command("bxt_camera_select");
	CHECK(Printed("Usage: bxt_camera_select"));
	command("bxt_camera_list");
	CHECK(Printed("1. 1 at 100 0 0, field of view 50\n"));

	// Other maps have their own.
	fake.level = "maps/c1a1.bsp";
	command("bxt_camera_list");
	CHECK(Printed("There's no camera on this map"));
	command("bxt_camera_set", { "7", "0", "0", "0", "0" });
	fov = "77";
	CHECK(seen() == 7);
	command("bxt_camera_remove");
	fake.level = "maps/c1a0.bsp";
	CHECK(seen() == 300 && fov == "30");

	// Slowly to another one. The angles go the shorter way, from -170 to 170.
	Glide glide;
	const Glide::View from = { { { 0, 0, 0 }, { 0, -170, 0 } }, 30 }, to = { { { 100, 0, 0 }, { 10, 170, 0 } }, 50 };
	CHECK(glide.Step(to, 1).fov == 50);
	glide.Start(from, 2);
	CHECK(glide.Step(to, 0).place.origin.x == 0);
	const auto middle = glide.Step(to, 1);
	CHECK(Near(middle.place.origin.x, 50) && Near(middle.place.angles.y, -180) && Near(middle.place.angles.x, 5) && Near(middle.fov, 40));
	CHECK(glide.Step(to, 0.5).place.origin.x > 75);
	CHECK(glide.Step(to, 0.5).place.origin.x == 100 && glide.Step(to, 0).place.origin.x == 100);
	glide.Start(from, 0);
	CHECK(glide.Step(to, 0).place.origin.x == 100);

	// Every camera has its own time.
	fake.cvars["bxt_camera_select_time"] = "0.2";
	command("bxt_camera_auto_copy");
	command("bxt_camera_select", { "1" });
	float last = seen();
	CHECK(last > 100 && last <= 300 && fov == "50");
	for (int i = 0; i < 100 && last != 100; ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
		const float now = seen();
		CHECK(now <= last);
		last = now;
	}
	CHECK(last == 100);
	fake.cvars["bxt_camera_select_time"] = "0";
	command("bxt_camera_auto_copy");

	// The speed.
	auto& speed = fake.cvars["bxt_camera_speed"];
	command("bxt_camera_speed_up");
	CHECK(speed == "1.5" && Printed("The speed of the camera is 1.5."));
	command("bxt_camera_speed_down");
	command("bxt_camera_speed_down");
	CHECK(speed == "0.75");
	for (int i = 0; i < 30; ++i)
		Command("bxt_camera_speed_down");
	CHECK(speed == "0.1");
	for (int i = 0; i < 30; ++i)
		Command("bxt_camera_speed_up");
	CHECK(speed == "20");
	speed = "2";
	const auto move = reinterpret_cast<decltype(&GameCreateMove)>(fake.hooks[reinterpret_cast<void*>(GameCreateMove)]);
	usercmd_t cmd;
	command("bxt_camera_set", { "0", "0", "0", "0", "-5" });
	command("bxt_camera_control");
	keys = {};
	keys.forwardmove = 100;
	move(0.1f, &cmd, 1);
	CHECK(seen() == 20 && cmd.forwardmove == 0);
	speed = "1";
	// A new one starts at the camera that is controlled, and then the player controls the new one.
	command("bxt_camera_add");
	CHECK(Printed("bxt_camera_set 20.00 "));
	move(0.1f, &cmd, 1);
	CHECK(seen() > 20);
	command("bxt_camera_select", { "1" });
	CHECK(seen() == 20);
	command("bxt_camera_remove");
	move(0.1f, &cmd, 1);
	CHECK(Printed("You control the player again.") && cmd.forwardmove == 100);
	for (int i = 0; i < 3; ++i)
		command("bxt_camera_remove");
	DrawFrame();
	CHECK(DrawFrame() == 1);
	keys = {};
	fov = "90";
}

static void TestFollow()
{
	using Mode = Follow::Mode;
	const auto free = [](const Vec3&, const Vec3&) { return 1.0f; };
	Follower follower;
	Target target;
	target.center = { 100, 100, 0 };
	FollowSettings settings;
	settings.distance = 100;
	settings.height = 0;

	// Turning towards it.
	Place place;
	follower.Step(Mode::LOOK, target, settings, 0.01, free, place);
	CHECK(Near(place.angles.y, 45) && Near(place.angles.x, 0) && place.origin.x == 0);
	follower.Reset();
	target.center = { 0, -100, 100 };
	follower.Step(Mode::LOOK, target, settings, 0.01, free, place);
	CHECK(Near(place.angles.y, -90) && Near(place.angles.x, -45));

	// Behind something that goes steadily, it isn't late, and small steps are smooth.
	follower.Reset();
	double last_x = 0, most = 0, least = 1000;
	for (int i = 0; i <= 300; ++i) {
		target.center = { static_cast<float>(i / 10 * 30), 0, 0 };
		follower.Step(Mode::BEHIND, target, settings, 0.01, free, place);
		if (i > 200) {
			most = std::max(most, place.origin.x - last_x);
			least = std::min(least, place.origin.x - last_x);
		}
		last_x = place.origin.x;
	}
	CHECK(least > 0 && most < 8);
	CHECK(std::abs(last_x + 100 - 900) < 20 && Near(place.angles.y, 0));

	// The shorter way around, and a teleport.
	target.yaw = 170;
	target.center = { 5000, 0, 0 };
	follower.Step(Mode::BEHIND, target, settings, 0.01, free, place);
	CHECK(place.origin.x > 5090 && std::abs(place.angles.y - 170) < 0.1);
	target.yaw = -170;
	for (int i = 0; i < 300; ++i) {
		follower.Step(Mode::BEHIND, target, settings, 0.01, free, place);
		CHECK(std::abs(place.angles.y) > 169.9);
	}
	CHECK(std::abs(place.angles.y + 170) < 0.1);

	// From the right side of the target, and from in front of it.
	{
		auto turned = settings;
		turned.smooth = 0;
		turned.side = 90;
		target.yaw = 0;
		follower.Reset();
		follower.Step(Mode::BEHIND, target, turned, 0.01, free, place);
		CHECK(Near(place.origin.x, 5000) && Near(place.origin.y, -100) && Near(place.angles.y, 90));
		turned.side = 180;
		follower.Step(Mode::BEHIND, target, turned, 0.01, free, place);
		CHECK(Near(place.origin.x, 5100) && std::abs(std::abs(place.angles.y) - 180) < 0.1);
		// From above, and not further than that.
		const auto far_away = [&] { return std::hypot(place.origin.x - 5000, place.origin.y, place.origin.z); };
		const double distance = far_away();
		turned.tilt = 89;
		turned.height = 50;
		follower.Step(Mode::BEHIND, target, turned, 0.01, free, place);
		CHECK(Near(place.angles.x, 90) && std::abs(place.origin.x - 5000) < 0.1);
		turned = settings;
		turned.smooth = 0;

		// The mouse turns it at once, also while time stands still, and then it goes back slowly.
		Orbit orbit{ true, true, 90, 30 };
		follower.Step(Mode::BEHIND, target, turned, 0, free, place, &orbit, 0.01);
		CHECK(Near(place.angles.y, 90) && std::abs(place.origin.x - 5000) < 0.1 && place.origin.z > 40 && Near(far_away(), distance));
		CHECK(Near(follower.Angles().yaw, 90) && Near(follower.Angles().tilt, 30));
		follower.Step(Mode::BEHIND, target, turned, 0, free, place, nullptr, 0.1);
		CHECK(place.angles.y < 90 && place.angles.y > 70);
		for (int i = 0; i < 6; ++i)
			follower.Step(Mode::BEHIND, target, turned, 0, free, place, nullptr, 0.1);
		CHECK(Near(place.angles.y, 0) && Near(place.origin.x, 4900) && Near(follower.Angles().tilt, 0));
		// The same height as before, and only around it.
		turned.level = 1;
		place.origin.z = 70;
		place.angles.x = 12;
		follower.Step(Mode::BEHIND, target, turned, 0.01, free, place, &orbit);
		CHECK(Near(place.origin.z, 70) && Near(place.angles.x, 12) && Near(place.angles.y, 90) && Near(place.origin.y, -100));
	}

	// A wall halfway, and then it slowly goes back.
	const auto wall = [](const Vec3&, const Vec3&) { return 0.5f; };
	target.yaw = 0;
	follower.Reset();
	settings.smooth = 0;
	follower.Step(Mode::BEHIND, target, settings, 0.01, wall, place);
	CHECK(Near(place.origin.x, 4956));
	follower.Step(Mode::BEHIND, target, settings, 0.01, free, place);
	CHECK(place.origin.x < 4956 && place.origin.x > 4940);
	for (int i = 0; i < 300; ++i)
		follower.Step(Mode::BEHIND, target, settings, 0.01, free, place);
	CHECK(std::abs(place.origin.x - 4900) < 0.1);

	// Jumping again and again while running, with ducking in the air. The camera only sees that it runs.
	bool knows_ground = true;
	const auto jump = [&](float steady, float smooth, const Follower::Trace& trace) {
		follower.Reset();
		settings.smooth = smooth;
		settings.steady = steady;
		double lowest = 10000, highest = -10000;
		for (int i = 0; i < 1000; ++i) {
			const double t = i % 67 * 0.01;
			const bool ducks = i % 67 > 40;
			const bool stands = i < 67 || i % 67 == 0;
			target.on_ground = stands && knows_ground;
			target.feet = stands ? 0 : static_cast<float>(268 * t - 400 * t * t + (ducks ? 18 : 0));
			target.center = { i * 3.0f, 0, target.feet + (ducks ? 30 : 64) };
			follower.Step(Mode::BEHIND, target, settings, 0.01, trace, place);
			if (i > 300) {
				lowest = std::min<double>(lowest, place.origin.z);
				highest = std::max<double>(highest, place.origin.z);
			}
		}
		return highest - lowest;
	};
	CHECK(jump(0, 0.2f, free) > 30);
	CHECK(jump(1, 0.2f, free) < 6);
	CHECK(jump(1, 0, free) < 6);
	// The same if it's never known that the player is on the ground.
	knows_ground = false;
	CHECK(jump(0, 0, free) > 30);
	CHECK(jump(1, 0.2f, free) < 6);
	CHECK(jump(1, 0, free) < 6);
	knows_ground = true;
	const double half = jump(0.5f, 0, free);
	CHECK(half > 10 && half < 40);

	// It follows to a higher place, down into a pit, and up a ladder.
	const auto stand = [&](float feet, bool on_ground, int frames) {
		target.feet = feet;
		target.center.z = feet + 64;
		target.on_ground = on_ground;
		for (int i = 0; i < frames; ++i)
			follower.Step(Mode::BEHIND, target, settings, 0.01, free, place);
		return place.origin.z;
	};
	settings.steady = 1;
	settings.smooth = 0;
	follower.Reset();
	CHECK(Near(stand(0, true, 1), 64));
	CHECK(Near(stand(40, false, 5), 64));
	CHECK(std::abs(stand(40, true, 100) - 104) < 0.1);
	CHECK(Near(stand(-200, false, 1), -136));
	CHECK(std::abs(stand(-100, false, 200) - (-36)) < 0.1);
	// The ceiling of a vent is right above a player who just ducked.
	stand(0, true, 100);
	target.center.z = 30;
	const auto ceiling = [](const Vec3& from, const Vec3& to) {
		return to.z <= 40 ? 1.0f : from.z >= 40 ? 0.0f : (40 - from.z) / (to.z - from.z);
	};
	follower.Step(Mode::BEHIND, target, settings, 0.01, ceiling, place);
	CHECK(place.origin.z > 30 && place.origin.z < 40);
	target.on_ground = true;
	settings = {};
	target.feet = 0;

	// It stays at its height and doesn't turn up and down.
	settings.level = 1;
	settings.distance = 100;
	place = { { 0, 0, 500 }, { 10, 0, 0 } };
	target.center = { 1000, 0, 64 };
	follower.Reset();
	follower.Step(Mode::LOOK, target, settings, 0.01, free, place);
	CHECK(place.angles.x == 10 && Near(place.angles.y, 0));
	target.yaw = 90;
	follower.Reset();
	for (int i = 0; i < 100; ++i) {
		target.center = { 1000, 0, 64.0f + i };
		follower.Step(Mode::BEHIND, target, settings, 0.01, i < 50 ? Follower::Trace(wall) : Follower::Trace(free), place);
		CHECK(place.origin.z == 500 && place.angles.x == 10 && place.origin.y <= -45);
	}
	settings = {};
	target.yaw = 0;

	const Place view = { { 0, 0, 0 }, { 0, 90, 0 } };
	CHECK(InPicture(view, 90, 0.75f, { 0, 100, 0 }) && InPicture(view, 90, 0.75f, { 99, 100, 0 }));
	CHECK(!InPicture(view, 90, 0.75f, { 101, 100, 0 }) && !InPicture(view, 90, 0.75f, { 0, -100, 0 }));
	CHECK(InPicture(view, 90, 0.75f, { 0, 100, -74 }) && !InPicture(view, 90, 0.75f, { 0, 100, 76 }));

	place = {};
	target.radius = 10;
	target.center = { 100, 10, 0 };
	CHECK(Near(MissAngle(place, target), 0));
	target.center = { 100, 110, 0 };
	CHECK(Near(MissAngle(place, target), 45));
	target.center = { -100, 0, 0 };
	CHECK(MissAngle(place, target) == 180);

	// In the game. A monster is in front of the player, who looks at 0 22 3 from 11 0 0.
	const auto old_entities = fake.entities;
	const auto monster_model = std::make_unique<model_t>(), door_model = std::make_unique<model_t>();
	std::strcpy(monster_model->name, "models/zombie.mdl");
	monster_model->type = mod_studio;
	std::strcpy(door_model->name, "*5");
	door_model->type = mod_brush;
	for (int i = 0; i < 3; ++i) {
		door_model->mins[i] = -200;
		door_model->maxs[i] = 200;
	}
	auto& monster = fake.entities[8];
	auto& door = fake.entities[9];
	monster.index = 8;
	door.index = 9;
	monster.model = monster_model.get();
	door.model = door_model.get();
	const auto show = [&] {
		const auto add = Detour<int __cdecl(int, cl_entity_t*, char*)>("client:HUD_AddEntity");
		add(ET_NORMAL, &monster, monster_model->name);
		add(ET_NORMAL, &door, door_model->name);
	};
	monster.curstate.maxs[2] = 72;
	monster.curstate.mins[0] = -16;
	monster.curstate.maxs[0] = 16;
	const auto command = [](const char* name, std::vector<const char*> args = {}) {
		fake.console.clear();
		Command(name, args);
	};
	command("bxt_camera_follow", { "player" });
	CHECK(Printed("There's no camera on this map"));
	command("bxt_camera_set", { "11", "-100", "0", "0", "0" });
	command("bxt_camera_follow");
	CHECK(Printed("Usage: bxt_camera_follow") && Printed("doesn't follow anything"));
	command("bxt_camera_follow", { "player", "around" });
	CHECK(Printed("Usage: bxt_camera_follow"));
	command("bxt_camera_follow", { "2000" });
	CHECK(Printed("Entity 2000 isn't near you or the camera now."));

	command("bxt_camera_follow", { "player" });
	CHECK(Printed("The camera looks at the player."));
	const auto angles = [] {
		DrawFrame();
		DrawFrame();
		fake.console.clear();
		Command("bxt_camera_list");
		return fake.console;
	};
	CHECK(angles().find("(selected), looks at the player") != std::string::npos);
	// It looks up along the y axis now, which is what controlling it prints at the end.
	command("bxt_camera_control");
	command("bxt_camera_control");
	CHECK(Printed("bxt_camera_set 11.00 -100.00 0.00 -0.00 90.00") || Printed("bxt_camera_set 11.00 -100.00 0.00 0.00 90.00"));

	command("bxt_camera_follow", { "aim" });
	CHECK(Printed("There's nothing where you are looking."));
	DrawFrame();
	// In the menu, the camera waits until there is something.
	const auto press = [](int key) {
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 1);
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 0);
	};
	const auto drawn = [](const std::string& text) {
		fake.drawn.clear(); fake.selected.clear();
		DrawFrame();
		return fake.drawn.find(text) != std::string::npos;
	};
	Command("bxt_camera_menu");
	drawn("");
	press('i');
	for (const char letter : std::string("follow style"))
		press(letter == ' ' ? K_SPACE : letter);
	drawn("");
	press(K_ENTER);
	drawn("");
	press(K_UPARROW);
	CHECK(drawn("Follow") && IsSelected("Follow"));
	press(K_RIGHTARROW);
	CHECK(drawn("An entity, none picked yet") && Selected()->follow.mode == Follow::Mode::OFF);
	press(K_RIGHTARROW);
	CHECK(drawn("Your projectiles") && !drawn("none picked yet"));
	press(K_RIGHTARROW);
	CHECK(drawn("Nothing") && !drawn("Your projectiles"));
	press(K_RIGHTARROW);
	drawn("");
	GoToName(press, [&](const std::string& name) { drawn(""); return IsSelected(name); }, "Aim at an entity");
	press(K_RIGHTARROW);
	CHECK(drawn("Aim at an entity now"));
	Command("bxt_camera_menu");
	const double yaw = 22 * 3.14159265 / 180;
	for (auto* entity : { &monster, &door }) {
		entity->origin[0] = static_cast<float>(11 + 300 * std::cos(yaw));
		entity->origin[1] = static_cast<float>(300 * std::sin(yaw));
	}
	monster.origin[2] = -36;
	show();
	DrawFrame();
	DrawFrame();
	CHECK(angles().find("looks at the player") != std::string::npos);
	std::this_thread::sleep_for(std::chrono::milliseconds(350));
	CHECK(angles().find("looks at entity 8") != std::string::npos);
	command("bxt_camera_follow", { "aim", "behind" });
	CHECK(Printed("The camera moves behind entity 8 (models/zombie.mdl)."));
	DrawFrame();
	DrawFrame();
	CHECK(drawn_origins.size() == 3 && std::abs(drawn_origins[1] - (monster.origin[0] - 150)) < 0.1);
	// It can fly somewhere else in the meantime, and moves behind it again after that.
	const float followed = drawn_origins[1];
	keys = {};
	keys.forwardmove = 1000;
	const auto fly = [&] {
		usercmd_t cmd{};
		const auto move = reinterpret_cast<decltype(&GameCreateMove)>(fake.hooks[reinterpret_cast<void*>(GameCreateMove)]);
		for (int i = 0; i < 5; ++i) {
			move(0.1f, &cmd, 1);
			DrawFrame();
		}
	};
	command("bxt_camera_control");
	CHECK(Printed("You control the camera.") && Printed("Then the camera follows again."));
	fly();
	const float flown = drawn_origins[1];
	CHECK(std::abs(flown - followed) > 100);
	command("bxt_camera_save_all");
	command("bxt_camera_control");
	CHECK(Printed("the camera moves behind entity 8 (models/zombie.mdl) again."));
	DrawFrame();
	CHECK(std::abs(drawn_origins[1] - flown) < 100);
	for (int i = 0; i < 3; ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(250));
		DrawFrame();
	}
	CHECK(std::abs(drawn_origins[1] - followed) < 0.1);
	// One that only looks at it turns freely, and stays where it flew.
	command("bxt_camera_follow", { "player" });
	DrawFrame();
	command("bxt_camera_control");
	fly();
	const auto listed_x = [&] {
		command("bxt_camera_list");
		float x = 0, y = 0;
		CHECK(std::sscanf(fake.console.c_str() + fake.console.find(" at "), " at %f %f", &x, &y) == 2);
		return x;
	};
	const float free_place = listed_x();
	command("bxt_camera_control");
	DrawFrame();
	CHECK(std::abs(listed_x() - free_place) < 0.1 && std::abs(free_place - followed) > 100);
	command("bxt_camera_follow", { "8", "behind" });
	for (int i = 0; i < 3; ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(20));
		DrawFrame();
	}
	fake.cvars["bxt_camera_follow_distance"] = "100";
	DrawFrame();
	DrawFrame();
	CHECK(std::abs(drawn_origins[1] - (monster.origin[0] - 100)) < 0.1);
	fake.cvars["bxt_camera_follow_distance"] = "150";
	DrawFrame();
	DrawFrame();
	// The mouse turns it around the monster, and the player still moves but doesn't turn. The fake game turns 5 degrees each time.
	{
		const auto move = reinterpret_cast<decltype(&GameCreateMove)>(fake.hooks[reinterpret_cast<void*>(GameCreateMove)]);
		const auto side = [] { return fake.cvars["bxt_camera_follow_side"]; };
		const auto wait = [] {
			for (int i = 0; i < 4; ++i) {
				std::this_thread::sleep_for(std::chrono::milliseconds(200));
				DrawFrame();
			}
		};
		const float behind = drawn_origins[1], target_x = monster.origin[0];
		usercmd_t cmd{};
		const auto turn = [&](int count) {
			for (int i = 0; i < count; ++i) {
				move(0.1f, &cmd, 1);
				DrawFrame();
			}
		};
		command("bxt_camera_orbit");
		CHECK(Printed("The mouse turns the camera now"));
		DrawFrame();
		CHECK(std::abs(drawn_origins[1] - behind) < 0.1);
		const float player = fake.angles[1];
		turn(18);
		CHECK(std::abs(drawn_origins[1] - target_x) < 0.5 && fake.angles[1] == player && cmd.viewangles[1] == player);
		CHECK(cmd.forwardmove == keys.forwardmove && keys.forwardmove != 0 && side() == "0");
		// Not while it's hidden, or while it flies.
		fake.cvars["bxt_camera"] = "0";
		move(0.1f, &cmd, 1);
		CHECK(fake.angles[1] == player + 5);
		fake.angles[1] = player;
		fake.cvars["bxt_camera"] = "1";
		command("bxt_camera_orbit");
		CHECK(Printed("The mouse is for the player again, and the camera moves behind entity 8"));
		DrawFrame();
		CHECK(std::abs(drawn_origins[1] - behind) > 50);
		wait();
		CHECK(std::abs(drawn_origins[1] - behind) < 0.1);

		// It keeps the angle, which is saved.
		fake.cvars["bxt_camera_follow_keep_angle"] = "1";
		command("bxt_camera_orbit");
		DrawFrame();
		turn(18);
		CHECK(std::abs(std::atof(side().c_str()) - 90) < 0.1);
		command("bxt_camera_orbit");
		CHECK(Printed("the camera keeps this angle"));
		wait();
		CHECK(std::abs(drawn_origins[1] - target_x) < 0.5);
		fake.cvars["bxt_camera_follow_keep_angle"] = "0";
		fake.cvars["bxt_camera_follow_side"] = "0";

		// The player turns when they move or shoot.
		const auto old_keys = keys;
		command("bxt_camera_follow", { "player", "behind" });
		DrawFrame();
		command("bxt_camera_orbit");
		DrawFrame();
		keys = {};
		const float standing = fake.angles[1];
		turn(3);
		CHECK(fake.angles[1] == standing);
		keys.buttons = IN_ATTACK;
		turn(1);
		CHECK(std::abs(fake.angles[1] - (22 + 20)) < 0.1 && cmd.viewangles[1] == fake.angles[1] && std::abs(fake.angles[0]) < 0.1);
		// Or only the camera does.
		fake.cvars["bxt_camera_orbit_player"] = "0";
		const float aims = fake.angles[1];
		turn(2);
		CHECK(fake.angles[1] == aims && cmd.viewangles[1] == aims && cmd.buttons == IN_ATTACK);
		fake.cvars["bxt_camera_orbit_player"] = "1";
		// Placing it somewhere ends it.
		command("bxt_camera_set", { "0", "0", "0", "0", "0" });
		turn(1);
		CHECK(fake.angles[1] == aims + 5);
		command("bxt_camera_orbit");
		CHECK(Printed("This only works for a camera that moves behind something."));
		keys = old_keys;
		command("bxt_camera_follow", { "8", "behind" });
		for (int i = 0; i < 3; ++i)
			DrawFrame();
	}

	// The monster is gone, and something else gets its number.
	const float before = drawn_origins[1];
	monster.origin[0] += 100;
	monster.model = door_model.get();
	DrawFrame();
	CHECK(drawn_origins[1] == before);
	monster.model = monster_model.get();
	// The server also sends it when nobody is near it.
	const auto pack = Detour<int __cdecl(entity_state_t*, int, edict_t*, edict_t*, int, int, unsigned char*)>("server:AddToFullPack");
	fake.cvars["bxt_camera_far_entities"] = "0";
	DrawFrame();
	entity_state_t state{};
	pack(&state, 1, &fake.edicts[1], &fake.edicts[1], 0, 0, player_pvs);
	CHECK(pack(&state, 7, &fake.edicts[7], &fake.edicts[1], 0, 0, player_pvs) == 0);
	Detour<int __cdecl(int, cl_entity_t*, char*)>("client:HUD_AddEntity")(ET_NORMAL, &fake.entities[7], nullptr);
	DrawFrame();
	command("bxt_camera_follow", { "7" });
	CHECK(Printed("looks at entity 7"));
	DrawFrame();
	pack(&state, 1, &fake.edicts[1], &fake.edicts[1], 0, 0, player_pvs);
	CHECK(pack(&state, 7, &fake.edicts[7], &fake.edicts[1], 0, 0, player_pvs) == 1);
	show();
	DrawFrame();
	command("bxt_camera_follow", { "8", "behind" });
	fake.cvars["bxt_camera_far_entities"] = "1";

	// Placing it somewhere stops moving behind something.
	command("bxt_camera_set", { "0", "0", "0", "0", "0" });
	command("bxt_camera_list");
	CHECK(!Printed("moves behind"));
	show();
	DrawFrame();
	command("bxt_camera_follow", { "9" });
	CHECK(Printed("looks at entity 9 (*5)"));
	command("bxt_camera_follow", { "off" });
	CHECK(Printed("doesn't follow anything now"));

	// The player jumps, and in some engines 0 is in the air, and in others -1.
	const auto old_params = params;
	params.frametime = 0.01f;
	params.viewheight[2] = 28;
	command("bxt_camera_follow", { "player", "behind" });
	fake.cvars["bxt_camera_follow_steady"] = "1";
	fake.cvars["bxt_camera_follow_smooth"] = "0";
	const auto height = [&](float feet, int ground) {
		params.onground = ground;
		params.simorg[2] = feet + 36;
		params.vieworg[2] = feet + 64;
		DrawFrame();
		command("bxt_camera_list");
		float x, y, z = 0;
		const auto start = fake.console.find(" at ");
		CHECK(start != std::string::npos && std::sscanf(fake.console.c_str() + start, " at %f %f %f", &x, &y, &z) == 3);
		return z;
	};
	for (const int air : { 0, -1 }) {
		const int ground = air + 1;
		height(0, air);
		for (int i = 0; i < 20; ++i)
			height(0, ground);
		const float start = height(0, ground);
		CHECK(Near(start, 64 + 40));
		for (int hop = 0; hop < 5; ++hop) {
			for (int i = 1; i < 67; ++i)
				CHECK(std::abs(height(268 * i * 0.01f - 400 * i * i * 0.0001f, air) - start) <= 1);
			height(0, ground);
		}
	}
	fake.cvars["bxt_camera_follow_steady"] = "0";

	// It waits until the player is in the picture. The player is at 11 0 64.
	const auto turned = [&] {
		height(0, 0);
		fake.console.clear();
		Command("bxt_camera_lock");
		Command("bxt_camera_lock");
		Command("bxt_camera_control");
		Command("bxt_camera_control");
		return fake.console;
	};
	const auto looks = [&](const char* angles) { return turned().find(angles) != std::string::npos; };
	fake.cvars["bxt_camera_follow_wait"] = "1";
	command("bxt_camera_set", { "11", "-100", "64", "0", "0" });
	command("bxt_camera_follow", { "player" });
	CHECK(looks("0.00 0.00\n"));
	command("bxt_camera_set", { "11", "-100", "64", "0", "60" });
	CHECK(looks("0.00 90.00\n"));
	// Loading the level again starts from the same place.
	Detour<void __cdecl()>("client:HUD_VidInit")();
	fake.cvars["bxt_camera_fov"] = "20";
	CHECK(looks("0.00 60.00\n"));
	fake.cvars["bxt_camera_fov"] = "90";
	CHECK(looks("0.00 90.00\n"));
	fake.cvars["bxt_camera_follow_wait"] = "0";
	height(0, 0);
	command("bxt_camera_follow", { "player", "behind" });
	height(0, 0);
	CHECK(height(30, -1) > 110);
	fake.cvars["bxt_camera_follow_smooth"] = "0.2";
	command("bxt_camera_follow", { "off" });
	params = old_params;

	// Walls: everything with x below 100 is empty, and the rest is solid.
	Recording recording(MakeMp4Encoder);
	static const auto api = MakeApi();
	BxtGame game(&api, nullptr, recording);
	CHECK(game.Trace({ 0, 0, 0 }, { 200, 0, 0 }) == 1);
	dclipnode_t nodes[] = { { 0, { CONTENTS_SOLID, 1 } }, { 1, { CONTENTS_EMPTY, CONTENTS_SOLID } } };
	mplane_t planes[2]{};
	planes[0].normal[0] = 1;
	planes[0].dist = 100;
	planes[1].normal[2] = 1;
	planes[1].dist = -50;
	fake.model.hulls[0].clipnodes = nodes;
	fake.model.hulls[0].planes = planes;
	fake.model.hulls[0].lastclipnode = 1;
	CHECK(Near(game.Trace({ 0, 0, 0 }, { 200, 0, 0 }), 0.5));
	CHECK(game.Trace({ 0, 0, 0 }, { 99, 500, 0 }) == 1);
	CHECK(Near(game.Trace({ 0, 0, 0 }, { 0, 0, -200 }), 0.25));
	CHECK(Near(game.Trace({ 0, 0, 150 }, { 200, 0, -250 }), 0.5));
	CHECK(game.Trace({ 150, 0, 0 }, { 0, 0, 0 }) == 1);

	// It loses the player after one second behind the wall, and not earlier.
	fake.cvars["bxt_camera_follow_smooth"] = "0";
	params.frametime = 0.1f;
	const auto walk = [&](float x, float y, int frames) {
		params.simorg[0] = view_x = x;
		params.simorg[1] = params.vieworg[1] = y;
		for (int i = 0; i < frames; ++i)
			DrawFrame();
	};
	const auto turned_to = [&](float expected) {
		float values[5] = {};
		command("bxt_camera_control");
		command("bxt_camera_control");
		const auto start = fake.console.find("bxt_camera_set ");
		return start != std::string::npos && std::sscanf(fake.console.c_str() + start, "bxt_camera_set %f %f %f %f %f",
			&values[0], &values[1], &values[2], &values[3], &values[4]) == 5 && std::abs(values[4] - expected) < 1;
	};
	for (const char* stop : { "0", "1", "2" }) {
		fake.cvars["bxt_camera_follow_stop"] = stop;
		command("bxt_camera_set", { "11", "-100", "0", "0", "60" });
		command("bxt_camera_follow", { "player" });
		walk(11, 0, 3);
		CHECK(turned_to(90));
		walk(150, 0, 7);
		CHECK(turned_to(35.7f));
		walk(11, 0, 2);
		CHECK(turned_to(90));
		walk(150, 0, 15);
		CHECK(turned_to(*stop == '2' ? 60 : 35.7f));
		walk(150, 100, 5);
		CHECK(turned_to(*stop == '0' ? 55.2f : *stop == '1' ? 35.7f : 60));
		// It follows again when it sees the player.
		walk(80, 0, 3);
		CHECK(turned_to(55.4f));
	}
	// The setting can change while it waits.
	walk(150, 0, 15);
	CHECK(turned_to(60));
	fake.cvars["bxt_camera_follow_stop"] = "0";
	walk(150, 0, 2);
	CHECK(turned_to(35.7f));
	fake.cvars["bxt_camera_follow_smooth"] = "0.2";
	params = old_params;
	view_x = 11;
	fake.model.hulls[0] = {};
	fake.entities = old_entities;
	command("bxt_camera_remove");
	DrawFrame();
}

static void TestClockFinder()
{
	double values[4] = { 1, 1, 1, 1 };
	const auto engine_start = reinterpret_cast<uintptr_t>(values);
	std::vector<uint8_t> code(30, 0xCC);
	for (int i = 0; i < 4; ++i) {
		const auto address = static_cast<uint32_t>(engine_start + 8 * i);
		std::memcpy(&code[1 + 7 * i], &address, 4);
	}
	bool readable = true;
	ClockFinder finder([&](uintptr_t address, void* out, size_t size) {
		std::memcpy(out, reinterpret_cast<void*>(address), size);
		return readable;
	});
	finder.Before();
	CHECK(finder.After(0.01f) == 0);
	finder.Start(code, engine_start, sizeof(values));
	const auto run = [&](int frames, bool good) {
		uintptr_t found = 0;
		for (int i = 0; i < frames && !found; ++i) {
			finder.Before();
			values[2] += good ? 0.01f : 0.5;
			values[1] += i % 2 ? 0.01f : 0;
			found = finder.After(0.01f);
		}
		return found;
	};
	CHECK(!run(5, true) && !run(20, false));
	readable = false;
	CHECK(!run(20, true));
	readable = true;
	CHECK(run(20, true) == engine_start + 16);
}

// Plays a demo in the fake engine, which reads packets when the engine's time is right.
static void DemoFrame(float passed = 0.01f, int loading = 0)
{
	Detour<int __cdecl(float)>("engine:Host_FilterTime")(passed);
	if (demo_playing && !loading) {
		client_time = demo_start + engine.time - demo_begins;
		fake.entities[1].curstate.messagenum = 1;
	}
	DrawFrame();
}

static void StartDemo()
{
	demo_playing = 1;
	client_time = 0;
	fake.entities[1].curstate.messagenum = 0;
	DemoFrame(0.01f, 1);
	Detour<void __cdecl()>("client:HUD_VidInit")();
	demo_begins = engine.time;
}

// A demo with two levels. In the first one, the game was paused for a second, and the messages of another plugin
// come before the ones of the game.
static void WriteDemo(const std::filesystem::path& path, bool finished)
{
	std::string data(544, '\0');
	data.replace(0, 6, "HLDEMO");
	data[12] = 48;
	const auto add = [&](const auto& value) { data.append(reinterpret_cast<const char*>(&value), sizeof(value)); };
	const auto frame = [&](char type, float time) {
		data += type;
		add(time);
		add(0);
	};
	const auto message = [&](char type, float time, float in_level, const std::string& text) {
		frame(type, time);
		std::string view(464, '\1');
		std::memcpy(&view[68], &in_level, sizeof(in_level));
		data += view;
		add(static_cast<int>(text.size()));
		data += text;
	};
	const auto level = [](const std::string& map) {
		// Something that only looks like the start of a level comes first.
		return std::string("\x0b\x30\0\0\0\x0b\x30\0\0\0", 10) + std::string(31, 'x') + std::string("valve\0Half-Life\0maps/", 21) + map + std::string(".bsp\0cycle\0", 11);
	};
	message(0, 500, 77, level("tl_a"));
	frame(5, 501);
	frame(2, 0);
	for (int i = 0; i <= 1000; ++i) {
		const float time = i * 0.01f;
		message(1, time, 100 + (time < 5 ? time : std::max(time - 1, 5.0f)), "\x48" "other");
		frame(3, time);
		data.append(64, 'c');
		frame(4, time);
		data.append(32, 'd');
		if (i % 100 == 0) {
			frame(6, time);
			data.append(84, 'e');
			frame(7, time);
			data.append(8, 'w');
			frame(8, time);
			add(1);
			add(5);
			data.append(5 + 16, 's');
			frame(9, time);
			add(3);
			data.append(3, 'b');
		}
	}
	message(1, 10, 109, level("tl_b"));
	message(1, 10, 109, "");
	for (int i = 1; i <= 2000; ++i)
		message(1, 10 + i * 0.01f, 1 + i * 0.01f, "\x07time");
	if (finished) {
		frame(5, 30);
		const int parts = static_cast<int>(data.size());
		std::memcpy(&data[540], &parts, sizeof(parts));
		add(0);
	} else {
		data.resize(data.size() - 100);
	}
	std::ofstream(path, std::ios::binary) << data;
}

static void TestTimes()
{
	CHECK(TimeText(65.9) == "1:05" && ReadTime("1:05") == 65 && ReadTime("65.5") == 65.5 && ReadTime("0") == 0);
	for (const auto text : { "", ":", "1:", ":1", "-1", "x", "1:2:3", "5 ", "nan", "inf" })
		CHECK(ReadTime(text) == -1);

	const std::filesystem::path path = "times test.dem";
	DemoTimes times;
	CHECK(!times.Open("no such.dem") && times.Done());
	for (const bool finished : { true, false }) {
		WriteDemo(path, finished);
		CHECK(times.Open(path) && !times.Done());
		times.Read(1000);
		CHECK(!times.Done());
		times.ReadAll();
		const auto same = [](double a, double b) { return std::abs(a - b) < 0.02; };
		const auto& levels = times.Levels();
		CHECK(times.Done() && same(times.Length(), 30) && levels.size() == 2);
		if (levels.size() != 2)
			return;
		CHECK(levels[0].map == "tl_a" && levels[0].start == 0 && levels[1].map == "tl_b" && same(levels[1].start, 10));
		CHECK(same(times.InLevel(0, 3), 103) && same(times.InLevel(0, 5.5), 105) && same(times.InLevel(0, 8), 107));
		CHECK(same(times.InDemo(0, 103), 3) && same(times.InDemo(0, 107), 8) && same(times.InDemo(0, 0), 0) && same(times.InDemo(0, 500), 10));
		CHECK(same(times.InLevel(1, 15), 6) && same(times.InDemo(1, 6), 15) && same(times.InDemo(1, 0), 10));
		CHECK(times.LevelAt(9.9) == 0 && times.LevelAt(10.1) == 1 && times.LevelAt(1000) == 1);
		CHECK(times.Find("tl_b", 1, 3) == 1 && times.Find("tl_b", 0, 3) == 1 && times.Find("tl_b", 0, 300) == 2 && times.Find("c1a0", 0, 3) == 2);
	}
	// Broken files don't have an end that makes sense.
	std::ofstream(path, std::ios::binary | std::ios::in).seekp(544) << "xxxxxxxxxxxxxxxxxx";
	CHECK(times.Open(path));
	times.ReadAll();
	CHECK(times.Levels().empty());
	times = DemoTimes();
	std::filesystem::remove(path);
}

static void TestHud()
{
	const auto frame = [](int shown, float crosshair) {
		huds = 0;
		DrawFrame();
		return huds == shown && game_cvars[0].value == crosshair && game_cvars[1].value == 1 && game_cvars[2].value == 0;
	};
	const auto draw_crosshair = Detour<void __cdecl(int, int)>("engine:DrawCrosshair");
	CHECK(frame(2, 1));
	Command("bxt_camera_hud");
	CHECK(Printed("The HUD is hidden.") && frame(0, 1));
	draw_crosshair(1, 2);
	CHECK(crosshairs == 0);
	// In versions of the game without that function.
	const auto function = fake.functions["engine:DrawCrosshair"];
	fake.functions["engine:DrawCrosshair"] = nullptr;
	CHECK(frame(0, 0) && std::string(game_cvars[0].string) == "1");
	fake.functions["engine:DrawCrosshair"] = function;
	Command("bxt_camera_hud");
	CHECK(Printed("The HUD is shown.") && frame(2, 1));
	draw_crosshair(1, 2);
	CHECK(crosshairs == 1);

	// In third person, it's where the player aims. The camera looks down a bit, so that's higher than the middle.
	const auto old_time = demo_playing;
	demo_playing = 0;
	Command("bxt_camera_set", { "0", "0", "0", "0", "0" });
	Command("bxt_camera_follow", { "player", "behind" });
	fake.cvars["bxt_camera_follow_smooth"] = "0";
	fake.cvars["bxt_camera_fov"] = "90";
	const int x = 640 / 2, y = 480 / 2;
	const auto crosshair = [&] {
		DrawFrame();
		DrawFrame();
		crosshair_x = crosshair_y = -1;
		draw_crosshair(x, y);
	};
	crosshair();
	CHECK(crosshair_x == x && crosshair_y == y);
	Command("bxt_camera_switch");
	crosshair();
	CHECK(crosshair_x == x && std::abs(y - crosshair_y - x * std::tan(std::atan2(40, 150))) < 4);
	// Something solid is close, so it's nearer to the middle.
	static pmtrace_s solid{};
	fake.client.PM_TraceLine = [](float*, float*, int, int, int) { return &solid; };
	solid.fraction = 50 / 8192.0f;
	crosshair();
	CHECK(crosshair_x == x && crosshair_y < y && y - crosshair_y < x * 0.1f);
	// Not while flying, or if the player doesn't want it.
	Command("bxt_camera_control");
	crosshair();
	CHECK(crosshair_y == y);
	Command("bxt_camera_control");
	fake.cvars["bxt_camera_crosshair"] = "0";
	crosshair();
	CHECK(crosshair_y == y);
	fake.cvars["bxt_camera_crosshair"] = "1";
	// From in front, the player aims at something behind the camera.
	solid.fraction = 1;
	fake.cvars["bxt_camera_follow_side"] = "180";
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	DrawFrame();
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	crosshair();
	CHECK(crosshair_x == -1);
	fake.cvars["bxt_camera_follow_side"] = "0";
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	DrawFrame();
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	crosshair();
	const int aim_y = crosshair_y;
	CHECK(crosshair_x == x && aim_y < y);

	// The engine knows best how it draws the view, for example if something else changes the field of view.
	const float half = std::tan(30 / 57.29578f), pitch = std::atan2(40.0f, 150.0f), yaw = 22 / 57.29578f;
	const auto place = params.vieworg;
	const float forward[] = { std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), -std::sin(pitch) };
	const float right[] = { std::sin(yaw), -std::cos(yaw), 0 };
	const float up[] = { std::sin(pitch) * std::cos(yaw), std::sin(pitch) * std::sin(yaw), std::cos(pitch) };
	const float eye[] = { place[0] - forward[0] * std::hypot(150.0f, 40.0f), place[1] - forward[1] * std::hypot(150.0f, 40.0f),
		place[2] - forward[2] * std::hypot(150.0f, 40.0f) };
	const float* const axes[] = { right, up, forward };
	for (int row = 0; row < 3; ++row) {
		const float sign = row == 2 ? -1.0f : 1.0f;
		gl_view[12 + row] = 0;
		for (int i = 0; i < 3; ++i) {
			gl_view[i * 4 + row] = sign * axes[row][i];
			gl_view[12 + row] -= sign * axes[row][i] * eye[i];
		}
	}
	gl_view[15] = 1;
	gl_projection[0] = 1 / half;
	gl_projection[5] = 640 / 480.0f / half;
	gl_projection[10] = -1;
	gl_projection[11] = -1;
	gl_projection[14] = -8;
	crosshair();
	CHECK(crosshair_x == x && std::abs((y - crosshair_y) - (y - aim_y) / half) < 3);
	Command("bxt_camera_status");
	CHECK(Printed("Crosshair: drawn, replaced: no, picture: unknown, bxt_cross: no, moved: ") && Printed("from the engine: yes"));
	std::fill_n(gl_projection, 16, 0.0f);
	crosshair();
	CHECK(crosshair_y == aim_y);

	// Bunnymod XT draws bxt_cross in the middle, so the plugin draws it instead.
	cross_on[0] = '1';
	game_cvars[3].value = 1;
	crosses = 0;
	fake_drawing = {};
	DrawFrame();
	CHECK(crosses == 0 && game_cvars[3].value == 1 && fake_drawing.lines.size() == 1 && fake_drawing.boxes.size() == 1);
	if (fake_drawing.lines.size() == 1 && fake_drawing.boxes.size() == 1) {
		const auto& lines = fake_drawing.lines[0];
		CHECK(lines.width == 2 && lines.lines.size() == 2);
		CHECK(lines.lines[0].x1 == x && lines.lines[0].y1 == aim_y - 3 && lines.lines[0].y2 == aim_y - 13);
		CHECK(lines.lines[1].y1 == aim_y && lines.lines[1].x1 == x - 3 && lines.lines[1].x2 == x - 13);
		CHECK(fake_drawing.boxes[0].x1 == x - 1.5f && fake_drawing.boxes[0].y2 == aim_y + 1.5f);
	}
	cross_outline[0] = '1';
	fake_drawing = {};
	DrawFrame();
	CHECK(fake_drawing.lines.size() == 2 && fake_drawing.lines[0].width == 1 && fake_drawing.lines[0].lines.size() == 12);
	// It's Bunnymod XT's own one again without the camera, and it stays hidden with the HUD.
	Command("bxt_camera_hud");
	crosses = 0;
	fake_drawing = {};
	DrawFrame();
	CHECK(fake_drawing.lines.empty());
	Command("bxt_camera_hud");
	fake.cvars["bxt_camera_crosshair"] = "0";
	crosses = 0;
	DrawFrame();
	CHECK(crosses == 1 && fake_drawing.lines.empty());
	fake.cvars["bxt_camera_crosshair"] = "1";
	cross_on[0] = '0';
	game_cvars[3].value = 0;

	// The plugin draws the game's crosshair if it has to.
	fake.functions["engine:DrawCrosshair"] = nullptr;
	fake_drawing = {};
	crosshair();
	CHECK(game_cvars[0].value == 0 && fake_drawing.rectangles >= 4);
	fake.client.pfnSetCrosshair = GameSetCrosshair;
	DrawFrame();
	const auto set = reinterpret_cast<decltype(&GameSetCrosshair)>(fake.hooks[reinterpret_cast<void*>(GameSetCrosshair)]);
	CHECK(set);
	if (set)
		set(5, { 10, 34, 0, 24 }, 1, 2, 3);
	CHECK(set_crosshairs == 1);
	static int sprite, sprite_x, sprite_y;
	fake.client.pfnSPR_Set = [](HSPRITE_HL hud, int, int, int) { sprite = hud; };
	fake.client.pfnSPR_DrawHoles = [](int, int left, int top, const wrect_t*) { sprite_x = left; sprite_y = top; };
	crosshair();
	CHECK(sprite == 5 && sprite_x == x - 12 && sprite_y == aim_y - 12);
	fake.functions["engine:DrawCrosshair"] = function;
	// Also if the engine has the function but doesn't use it.
	Command("bxt_camera_switch");
	DrawFrame();
	Command("bxt_camera_switch");
	sprite = 0;
	DrawFrame();
	CHECK(game_cvars[0].value == 1 && !sprite);
	for (int i = 0; i < 15; ++i)
		DrawFrame();
	CHECK(game_cvars[0].value == 0 && sprite == 5);
	Command("bxt_camera_status");
	CHECK(Printed("Crosshair: not drawn, replaced: yes, picture: yes"));
	fake.client.pfnSPR_Set = nullptr;
	Command("bxt_camera_switch");
	crosshair();
	CHECK(game_cvars[0].value == 1 && crosshair_y == y);
	fake.client.PM_TraceLine = nullptr;
	fake.cvars["bxt_camera_follow_smooth"] = "0.2";
	Command("bxt_camera_remove");
	demo_playing = old_time;
}

static void TestFolder()
{
	const std::filesystem::path folder = "demos for the tests/runs of today";
	std::filesystem::create_directories(folder / "hard");
	for (const auto name : { "run_10.dem", "run_2.dem", "hard/run_1.dem" })
		WriteDemo(folder / name, true);
	std::ofstream(folder / "run_3.dem") << "nothing";
	const auto old_order = fake.cvars["bxt_camera_demo_sort"];
	fake.cvars["bxt_camera_demo_sort"] = "name";
	const auto level = [](bool second) {
		fake.level = second ? "maps/tl_b.bsp" : "maps/tl_a.bsp";
		demo_start = second ? 1 : 100;
		StartDemo();
	};
	const auto frames = [](int count) {
		for (int i = 0; i < count; ++i)
			DemoFrame();
	};
	const auto leave = [&] {
		demo_playing = 0;
		fake.level = "";
		frames(250);
	};
	const auto plays = [](const std::string& name) {
		const bool same = fake.ran == "playdemo \"runs of today/" + name + "\"";
		fake.ran.clear();
		return same;
	};
	fake.ran.clear();
	fake.console.clear();
	Command("bxt_camera_demo_play_folder", { "no such folder" });
	CHECK(fake.ran.empty() && Printed("There are no demos in the folder \"no such folder\"."));
	Command("bxt_camera_demo_play_folder");
	CHECK(Printed("Usage: bxt_camera_demo_play_folder"));
	Command("bxt_camera_demo_next");
	CHECK(Printed("This only works while a folder plays."));

	// The time from the demo before doesn't matter.
	demo_playing = 1;
	client_time = 5000;
	Command("bxt_camera_demo_play_folder", { "Runs", "of", "today\\" });
	CHECK(plays("hard/run_1") && Printed("Playing 4 demos."));
	frames(5);
	stopped_sounds = 0;
	level(false);
	CHECK(stopped_sounds == 1);
	frames(900);
	CHECK(fake.ran.empty() && stopped_sounds == 1);
	fake.cvars["bxt_camera_demo_reset_sounds"] = "0";
	level(true);
	CHECK(stopped_sounds == 1);
	fake.cvars["bxt_camera_demo_reset_sounds"] = "1";
	frames(1900);
	CHECK(fake.ran.empty());
	frames(100);
	CHECK(plays("run_2") && client_time > 20.8 && client_time < 21);
	Command("bxt_camera_demo_next");
	CHECK(plays("run_3"));
	// This one can't be played.
	fake.console.clear();
	leave();
	CHECK(Printed("couldn't be played") && plays("run_10"));
	Command("bxt_camera_demo_previous");
	CHECK(plays("run_3"));
	Command("bxt_camera_demo_next");
	CHECK(plays("run_10"));
	fake.console.clear();
	Command("bxt_camera_demo_next");
	CHECK(fake.ran.empty() && Printed("This is the last demo"));
	// The last one ends like always.
	level(true);
	frames(2100);
	CHECK(client_time > 21.9 && fake.ran.empty());
	leave();
	Command("bxt_camera_demo_previous");
	CHECK(fake.ran.empty() && Printed("This only works while a folder plays."));

	// It's over when the player leaves, or starts another demo.
	for (const bool other : { false, true }) {
		Command("bxt_camera_demo_play_folder", { "runs of today" });
		CHECK(plays("hard/run_1"));
		level(false);
		frames(300);
		if (other) {
			Detour<void __cdecl(const char*)>("engine:Cbuf_AddText")("playdemo test\n");
			frames(10);
		} else {
			leave();
		}
		fake.console.clear();
		Command("bxt_camera_demo_next");
		CHECK(fake.ran.empty() && Printed("This only works while a folder plays."));
	}
	// A demo can end earlier than its file says.
	Command("bxt_camera_demo_play_folder", { "runs of today" });
	plays("");
	level(false);
	frames(10);
	level(true);
	frames(1950);
	leave();
	CHECK(plays("run_2"));
	level(false);
	// A video is called like the folder.
	fake.console.clear();
	Command("bxt_camera_set", { "0", "0", "0", "0", "0" });
	Command("bxt_camera_record");
	frames(5);
	Command("bxt_camera_record");
	CHECK(Printed("runs of today_camera_20"));
	fake.console.clear();
	Command("bxt_camera_demo_play_folder");
	CHECK(Printed("The folder stops after this demo.") && fake.ran.empty());
	std::filesystem::remove_all("demos for the tests");
	fake.cvars["bxt_camera_demo_sort"] = old_order;
	fake.level = "maps/c1a0.bsp";
	demo_start = 100;
	Detour<void __cdecl(const char*)>("engine:Cbuf_AddText")("playdemo test\n");
	StartDemo();
	frames(20);
}

// In a demo that plays.
static void TestTimeline()
{
	const auto add_text = Detour<void __cdecl(const char*)>("engine:Cbuf_AddText");
	const std::filesystem::path folder = "demos for the tests";
	std::filesystem::create_directory(folder);
	WriteDemo(folder / "long.dem", true);
	const auto start = [](bool second) {
		fake.level = second ? "maps/tl_b.bsp" : "maps/tl_a.bsp";
		demo_start = second ? 1 : 100;
		StartDemo();
	};
	const auto is = [](double time) { return std::abs(client_time - time) < 0.05; };
	const auto run = [&](double time) {
		int frames = 0;
		for (; frames < 500 && !is(time); ++frames) {
			DemoFrame();
			if (demo_start == 100 && client_time >= 109)
				start(true);
		}
		DemoFrame();
		return frames < 300 && is(time);
	};
	fake.console.clear();
	Command("bxt_camera_demo_goto", { "5" });
	CHECK(Printed("The file of this demo couldn't be read"));
	Command("bxt_camera_demo_goto");
	CHECK(Printed("Usage: bxt_camera_demo_goto"));

	add_text("playdemo long\n");
	start(false);
	Command("bxt_camera_demo_pause");
	Command("bxt_camera_demo_pause");
	for (int i = 0; i < 10; ++i)
		DemoFrame();
	Command("bxt_camera_demo_pause");
	fake.ran.clear();
	Command("bxt_camera_demo_goto", { "0:04" });
	CHECK(run(104) && fake.ran.empty());
	// To the next level, and after the pause in the recording.
	Command("bxt_camera_demo_goto", { "8" });
	CHECK(run(107));
	Command("bxt_camera_demo_goto", { "15" });
	CHECK(run(6) && demo_start == 1 && fake.ran.empty());
	for (int i = 0; i < 10; ++i)
		DemoFrame();
	CHECK(is(6));
	// Back to the level before, where the numbers of the button add up.
	Command("bxt_camera_demo_back", { "4" });
	CHECK(fake.ran == "playdemo \"long\"");
	fake.ran.clear();
	Command("bxt_camera_demo_back", { "3" });
	CHECK(fake.ran.empty());
	add_text("playdemo \"long\"\n");
	start(false);
	CHECK(run(107));
	// It doesn't end the demo.
	Command("bxt_camera_demo_goto", { "100" });
	CHECK(run(20.75));
	// Cameras for moments of the demo, also after going to another place in it.
	Command("bxt_camera_set", { "0", "0", "0", "0", "0" });
	Command("bxt_camera_auto_moment", { "12" });
	Command("bxt_camera_add", { "late" });
	fake.console.clear();
	Command("bxt_camera_auto_moment");
	CHECK(Printed("The camera \"late\" gets selected at 0:"));
	Command("bxt_camera_auto_moment", { "18" });
	const auto late = [] {
		fake.console.clear();
		Command("bxt_camera_list");
		const auto at = fake.console.find("(selected)"), line = fake.console.find("late at");
		return at != std::string::npos && line != std::string::npos && at > line;
	};
	fake.ran.clear();
	Command("bxt_camera_demo_goto", { "14" });
	add_text(fake.ran.c_str());
	start(false);
	run(5);
	CHECK(demo_start == 1 && !late());
	Command("bxt_camera_demo_goto", { "19" });
	CHECK(run(10) && late());
	Command("bxt_camera_previous");
	DemoFrame();
	CHECK(!late());
	// The first camera is selected again when the demo starts again, but not while the player changes another one.
	// Its map is the second level, so it only shows there.
	fake.client.pfnGetCvarFloat = [](char*) { return 0.0f; };
	const auto restart = [&](const char* goal, double time) {
		fake.ran.clear();
		Command("bxt_camera_demo_goto", { goal });
		CHECK(!fake.ran.empty());
		add_text(fake.ran.c_str());
		start(false);
		CHECK(run(time));
	};
	for (const bool menu : { false, true }) {
		Command("bxt_camera_select", { "late" });
		DemoFrame();
		CHECK(late());
		if (menu)
			Command("bxt_camera_menu");
		restart("13", 4);
		CHECK(late() == menu);
		restart("0", 100);
		for (int i = 0; i < 20; ++i)
			DemoFrame();
		Command("bxt_camera_demo_goto", { "14" });
		CHECK(run(5) && !late());
		if (menu)
			Command("bxt_camera_menu");
	}
	// Without cameras that switch, the player's choice stays.
	for (const auto name : { "1", "late" }) {
		Command("bxt_camera_select", { name });
		Command("bxt_camera_auto_moment_remove", { "all" });
	}
	restart("12", 3);
	CHECK(late());
	Command("bxt_camera_select", { "late" });
	Command("bxt_camera_remove");
	Command("bxt_camera_demo_goto", { "100" });
	CHECK(run(20.75));
	Command("bxt_camera_demo_pause");
	std::filesystem::remove_all(folder);
	fake.level = "maps/c1a0.bsp";
	demo_start = 100;
	add_text("playdemo test\n");
	StartDemo();
	for (int i = 0; i < 20; ++i)
		DemoFrame();
}

static void TestPlayback()
{
	DrawFrame();
	Command("bxt_camera_demo_pause");
	CHECK(Printed("This only works while a demo plays."));
	for (int i = 0; i < 20; ++i)
		DemoFrame();
	const auto add_text = Detour<void __cdecl(const char*)>("engine:Cbuf_AddText");
	add_text("playdemo \"my demo\"\n");
	add_text("playdemo test\n");
	StartDemo();
	// The demo can't turn off the mouse look, but the player can.
	added_text.clear();
	for (const auto text : { "-mlook", "\n", "-mlook\n", "+strafe\n", "-mlook 45\n", "-moveleft\n", "+strafe 45\n" })
		add_text(text);
	CHECK(added_text == "\n-mlook 45\n-moveleft\n+strafe 45\n");
	const auto is = [](double time) { return std::abs(client_time - time) < 0.02; };
	auto& cvars = fake.cvars;
	// Slower and faster, and back to the same time for the rest.
	const auto play = [](int frames) {
		const double before = client_time;
		for (int i = 0; i < frames; ++i)
			DemoFrame();
		return client_time - before;
	};
	// The first frames are for finding the clock.
	play(20);
	fake.console.clear();
	Command("bxt_camera_demo_slower");
	Command("bxt_camera_demo_slower");
	CHECK(cvars["bxt_camera_demo_speed"] == "0.5" && Printed("0.5x speed"));
	const double real_before = engine.time;
	CHECK(std::abs(play(200) - 1) < 0.02 && std::abs(frame_time - 0.005) < 0.0001);
	cvars["bxt_camera_demo_speed"] = "0.3";
	Command("bxt_camera_demo_slower");
	CHECK(cvars["bxt_camera_demo_speed"] == "0.25");
	cvars["bxt_camera_demo_speed"] = "0";
	CHECK(std::abs(play(200) - 0.2) < 0.02);
	for (int i = 0; i < 20; ++i)
		Command("bxt_camera_demo_faster");
	CHECK(cvars["bxt_camera_demo_speed"] == "8");
	CHECK(std::abs(play(40) - 3.2) < 0.1 && engine.time > real_before);
	Command("bxt_camera_demo_pause");
	CHECK(play(50) < 0.01);
	Command("bxt_camera_demo_pause");
	cvars["bxt_camera_demo_speed"] = "1";
	CHECK(std::abs(play(100) - 1) < 0.02);
	while (client_time < 109.995)
		DemoFrame();
	CHECK(is(110));

	// Keys work.
	Detour<void __cdecl(int, int)>("engine:Key_Event")(1, 1);
	CHECK(key_saw_demo == 0 && demo_playing == 1);

	// The camera flies while the demo is paused, and the engine's time stands still.
	Command("bxt_camera_set", { "0", "0", "0", "0", "0" });
	fake.angles[1] = 20;
	// The keys in the demo don't move it.
	const auto press = Detour<void __cdecl(int, int)>("engine:Key_Event");
	keys = {};
	keys.sidemove = 1000;
	press('w', 1);
	Command("bxt_camera_control");
	Command("bxt_camera_demo_pause");
	fake.drawn.clear(); fake.selected.clear();
	const auto start_time = engine.time;
	for (int i = 0; i < 100; ++i) {
		DemoFrame();
		CHECK(frame_time > 0 && frame_time < 0.0001);
	}
	std::this_thread::sleep_for(std::chrono::milliseconds(20));
	DemoFrame();
	CHECK(is(110) && std::abs(engine.time - start_time) < 0.0001);
	CHECK(fake.drawn.find("The demo is paused") != std::string::npos && fake.angles[1] == 20);
	fake.console.clear();
	Command("bxt_camera_control");
	CHECK(!Printed("bxt_camera_set 0.00 0.00 0.00") && Printed("bxt_camera_set"));
	press('w', 0);

	// This game turned the camera itself, so the pointer isn't used.
	press('w', 1);
	press('w', 0);
	mouse_x = 100;
	Command("bxt_camera_control");
	DemoFrame();
	CHECK(mouse_x == 100);
	Command("bxt_camera_control");

	// Forward, and still paused after.
	Command("bxt_camera_demo_forward");
	Command("bxt_camera_demo_forward", { "20" });
	int frames = 0;
	for (; frames < 1000 && !is(135); ++frames)
		DemoFrame();
	CHECK(frames < 150);
	DemoFrame();
	DemoFrame();
	CHECK(is(135));
	Command("bxt_camera_demo_pause");
	for (int i = 0; i < 100; ++i)
		DemoFrame();
	CHECK(is(136) && std::abs(frame_time - 0.01) < 0.0001);

	// Back starts the demo again.
	Command("bxt_camera_control");
	Command("bxt_camera_demo_back", { "20" });
	CHECK(fake.ran == "playdemo \"test\"");
	add_text(fake.ran.c_str());
	StartDemo();
	for (frames = 0; frames < 1000 && client_time < 116; ++frames)
		DemoFrame();
	CHECK(frames < 150 && client_time < 116.2);
	fake.drawn.clear(); fake.selected.clear();
	DemoFrame();
	CHECK(fake.drawn.find("Moving") == std::string::npos && fake.drawn.find("Controlling the camera") != std::string::npos);
	Command("bxt_camera_control");
	// To the start, and wrong values.
	fake.ran.clear();
	Command("bxt_camera_demo_back", { "500" });
	add_text(fake.ran.c_str());
	StartDemo();
	for (int i = 0; i < 20; ++i)
		DemoFrame();
	CHECK(client_time < 100.5);
	for (const auto text : { "0", "-1", "nan", "x" }) {
		fake.console.clear();
		Command("bxt_camera_demo_back", { text });
		CHECK(Printed("Usage: bxt_camera_demo_back"));
	}

	// The next level, and back to the one before.
	for (int i = 0; i < 300; ++i)
		DemoFrame();
	StartDemo();
	for (int i = 0; i < 300; ++i)
		DemoFrame();
	fake.ran.clear();
	Command("bxt_camera_demo_back", { "1" });
	CHECK(!fake.ran.empty());
	StartDemo();
	for (int i = 0; i < 10; ++i)
		DemoFrame();
	CHECK(client_time > 110);
	StartDemo();
	for (int i = 0; i < 40; ++i)
		DemoFrame();
	CHECK(client_time > 101.9 && client_time < 102.4);
	TestTimeline();
	TestFolder();
	TestHud();

	// The player's view is the one in the demo, and the camera's view comes after it.
	Command("bxt_camera_set", { "5", "6", "7", "0", "180" });
	DrawFrame();
	for (const bool on_stack : { false, true }) {
		params_on_stack = on_stack;
		triangle_calls = on_stack ? 2 : 1;
		for (int i = 0; i < 20; ++i) {
			demo_origin = 100.0f + i;
			CHECK(DrawFrame() == 3 && drawn_origins == (std::vector<float>{ demo_origin, 5, demo_origin }));
		}
		Command("bxt_camera_status");
		CHECK(Printed("drawn: yes, finished: yes, replaced by the demo: yes"));
	}
	CHECK(demo_playing == 1 && !Printed("This game doesn't draw the camera") && !gl_scissor);
	// The camera is placed at the player in the demo.
	fake.console.clear();
	Command("bxt_camera_place");
	CHECK(Printed("bxt_camera_set 119.00"));
	engine_views = ALWAYS_ONE;
	for (int i = 0; i < 20; ++i)
		CHECK(DrawFrame() == 1);
	CHECK(Printed("This game doesn't draw the camera"));
	engine_views = ALL_VIEWS;
	params_on_stack = false;
	triangle_calls = 1;

	// The engine can ask for the keys in demos too. Only the camera turns, and the pointer is the game's.
	{
		usercmd_t cmd = {};
		const auto create = reinterpret_cast<void (__cdecl*)(float, usercmd_t*, int)>(fake.hooks[reinterpret_cast<void*>(GameCreateMove)]);
		Command("bxt_camera_set", { "0", "0", "0", "0", "0" });
		Command("bxt_camera_control");
		press('w', 1);
		press('w', 0);
		const float before = fake.angles[1];
		fake.console.clear();
		for (int i = 0; i < 3; ++i) {
			create(0.01f, &cmd, 1);
			mouse_x = 50;
			DrawFrame();
		}
		CHECK(mouse_x == 50 && fake.angles[1] == before);
		Command("bxt_camera_status");
		CHECK(Printed("keys in demos: yes"));
		Command("bxt_camera_control");
		CHECK(Printed("bxt_camera_set 0.00 0.00 0.00") && !Printed("bxt_camera_set 0.00 0.00 0.00 0.00 0.00"));
		mouse_x = 0;

		// Turning it around the player, who stays as recorded.
		Command("bxt_camera_follow", { "player", "behind" });
		DrawFrame();
		Command("bxt_camera_orbit");
		DrawFrame();
		const float start = drawn_origins[1];
		for (int i = 0; i < 9; ++i) {
			create(0.01f, &cmd, 1);
			DrawFrame();
		}
		CHECK(std::abs(drawn_origins[1] - start) > 20 && fake.angles[1] == before);
		Command("bxt_camera_orbit");
		Command("bxt_camera_follow", { "off" });
	}

	// The mouse, without help from the game.
	game_turns = false;
	fake.client.pfnGetCvarFloat = [](char* name) {
		return std::string(name) == "sensitivity" ? 3.0f : std::string(name) == "m_yaw" ? 0.022f : 0.02f;
	};
	const auto place = [] {
		fake.console.clear();
		Command("bxt_camera_control");
		Command("bxt_camera_control");
		return fake.console;
	};
	keys = {};
	Command("bxt_camera_set", { "0", "0", "0", "0", "170" });
	Command("bxt_camera_control");
	mouse_x = 50;
	DrawFrame();
	mouse_x = -1000;
	mouse_y = 100;
	DrawFrame();
	Command("bxt_camera_control");
	CHECK(place().find("bxt_camera_set 0.00 0.00 0.00 6.00 -124.00") != std::string::npos);
	Command("bxt_camera_control");
	mouse_y = 100000;
	DrawFrame();
	DrawFrame();
	mouse_y = 100000;
	DrawFrame();
	// Not in the console, and after it only when the game gets a key.
	press('`', 1);
	mouse_x = 100;
	DrawFrame();
	CHECK(mouse_x == 100);
	press('w', 1);
	press('w', 0);
	DrawFrame();
	CHECK(mouse_x == 100);
	press('`', 1);
	DrawFrame();
	CHECK(mouse_x == 100);
	press('w', 1);
	press('w', 0);
	DrawFrame();
	CHECK(mouse_x == 0);
	Command("bxt_camera_control");
	CHECK(place().find("bxt_camera_set 0.00 0.00 0.00 89.00 -124.00") != std::string::npos);
	game_turns = true;

	// The game moves the pointer to another place.
	StillPointer still;
	int moved = 0;
	for (int i = 0; i < 200; ++i) {
		int x = 3 + (i >= 100 && i % 2), y = 0;
		if (still.Correct(x, y, i * 0.01))
			moved += x;
	}
	CHECK(moved >= 70 && moved <= 80 + 50);

	// An engine that doesn't tell the game about keys.
	fake.events[BXT_EVENT_UNLOAD](nullptr, "", nullptr);
	tells_game = false;
	Command("bxt_camera_control");
	DrawFrame();
	press('w', 1);
	std::this_thread::sleep_for(std::chrono::milliseconds(20));
	DrawFrame();
	press('w', 0);
	Command("bxt_camera_control");
	CHECK(place().find("bxt_camera_set 0.00") == std::string::npos);
	tells_game = true;
	engine_views = ALL_VIEWS;
	DrawFrame();
	CHECK(DrawFrame() == 3);

	// Another demo isn't paused, and after it the engine's time never goes back.
	Command("bxt_camera_demo_pause");
	DemoFrame();
	add_text("playdemo other");
	StartDemo();
	for (int i = 0; i < 100; ++i)
		DemoFrame();
	CHECK(is(101));
	Command("bxt_camera_demo_forward", { "50" });
	for (int i = 0; i < 200; ++i)
		DemoFrame();
	const auto time = engine.time;
	demo_playing = 0;
	DemoFrame();
	CHECK(engine.time > time);
	const auto after = engine.time;
	DemoFrame();
	CHECK(std::abs(engine.time - after - 0.01) < 0.0001);
	fake.console.clear();
	keys = {};
	fake.angles[0] = 10;
	fake.angles[1] = 20;
}

// Tests can leave cameras on the map.
static void RemoveCameras()
{
	do {
		fake.console.clear();
		Command("bxt_camera_remove");
		if (Printed("is locked"))
			Command("bxt_camera_lock");
	} while (!Printed("There's no camera on this map"));
}

static void TestAuto()
{
	auto& cvars = fake.cvars;
	RemoveCameras();
	const auto old_time = params.frametime;
	params.frametime = 0.1f;
	const auto name = [] {
		fake.console.clear();
		Command("bxt_camera_list");
		const auto selected = fake.console.find(" (selected)");
		const auto line = fake.console.rfind('\n', selected);
		const auto start = fake.console.find(". ", line) + 2;
		return selected == std::string::npos ? "" : fake.console.substr(start, fake.console.find(" at ", start) - start);
	};
	const auto wait = [](double seconds) {
		for (int i = 0; i < static_cast<int>(seconds * 10 + 0.5); ++i)
			DrawFrame();
	};
	// The player is at 11 0 0.
	Command("bxt_camera_add", { "a" });
	Command("bxt_camera_set", { "-200", "0", "0", "0", "0" });
	Command("bxt_camera_add", { "b" });
	Command("bxt_camera_set", { "-300", "0", "0", "0", "180" });
	Command("bxt_camera_add", { "c" });
	Command("bxt_camera_set", { "-100", "0", "0", "0", "0" });
	wait(10);
	CHECK(name() == "c");

	// After some seconds, or after its own ones.
	const auto all = [&](const char* when) {
		cvars["bxt_camera_auto_when"] = when;
		Command("bxt_camera_auto_copy");
	};
	cvars["bxt_camera_auto_seconds"] = "3";
	all("1");
	CHECK(Printed("All cameras of this map switch like \"c\" now."));
	cvars["bxt_camera_auto"] = "off";
	wait(5);
	CHECK(name() == "c");
	cvars["bxt_camera_auto"] = "1";
	wait(2.5);
	CHECK(name() == "c");
	wait(1);
	CHECK(name() == "a");
	cvars["bxt_camera_auto_seconds"] = "6";
	wait(4);
	CHECK(name() == "a");
	wait(2.5);
	CHECK(name() == "b" && cvars["bxt_camera_auto_seconds"] == "3");
	// Much time in one frame, while a demo moves forward: the rest of b, 3 seconds of c, and then a.
	params.frametime = 10;
	DrawFrame();
	params.frametime = 0;
	DrawFrame();
	params.frametime = 0.1f;
	CHECK(name() == "a");
	Command("bxt_camera_select", { "b" });
	// One that doesn't take part gets skipped, also in random order.
	Command("bxt_camera_select", { "c" });
	DrawFrame();
	cvars["bxt_camera_auto_use"] = "0";
	Command("bxt_camera_select", { "b" });
	wait(3.5);
	CHECK(name() == "a");
	cvars["bxt_camera_auto_random"] = "1";
	wait(6.5);
	CHECK(name() == "b" && cvars["bxt_camera_auto_random"] == "0");
	// Not while the player flies it or uses the menu.
	Command("bxt_camera_control");
	wait(10);
	CHECK(name() == "b");
	Command("bxt_camera_control");
	const auto press = [](int key) {
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 1);
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 0);
	};
	press('z'); // The last key before it would close it.
	Command("bxt_camera_menu");
	for (int i = 0; i < 10; ++i) {
		press(K_DOWNARROW);
		wait(1);
	}
	CHECK(name() == "b");
	// But while it's only open, it doesn't stop them for long.
	wait(1.5);
	CHECK(name() == "b");
	wait(1);
	CHECK(name() == "a");
	fake.console.clear();
	Command("bxt_camera_status");
	CHECK(Printed("Last switches: ") && Printed("\"b\" to \"a\" (after its seconds)"));
	Command("bxt_camera_menu");

	// The time starts when it sees the player, which only a and c do.
	Command("bxt_camera_select", { "b" });
	all("2");
	wait(20);
	CHECK(name() == "b");
	fake.console.clear();
	Command("bxt_camera_status");
	CHECK(Printed("Switching: \"b\" waits until it sees you"));
	cvars["bxt_camera_auto_use"] = "1";
	DrawFrame();
	Command("bxt_camera_select", { "a" });
	Command("bxt_camera_select", { "b" });
	DrawFrame();
	Command("bxt_camera_set", { "-300", "0", "0", "0", "0" });
	wait(2);
	Command("bxt_camera_set", { "-300", "0", "0", "0", "180" });
	wait(0.5);
	CHECK(name() == "b");
	wait(1);
	CHECK(name() == "a");

	// What happens while the player uses the menu isn't missed.
	Command("bxt_camera_select", { "b" });
	wait(1);
	press('z');
	Command("bxt_camera_menu");
	Command("bxt_camera_set", { "-300", "0", "0", "0", "0" });
	wait(1);
	Command("bxt_camera_set", { "-300", "0", "0", "0", "180" });
	wait(1.5);
	CHECK(name() == "b");
	wait(1);
	CHECK(name() == "a");
	Command("bxt_camera_menu");

	// Only when the player is out of its view, and then the nearest one that sees them.
	cvars["bxt_camera_auto_lost"] = "1";
	all("3");
	wait(20);
	CHECK(name() == "a");
	Command("bxt_camera_select", { "c" });
	DrawFrame();
	cvars["bxt_camera_auto_use"] = "1";
	Command("bxt_camera_select", { "b" });
	wait(0.5);
	CHECK(name() == "b");
	wait(1);
	CHECK(name() == "c");
	// One that moves behind the player is for when no other one sees them.
	Command("bxt_camera_add", { "behind" });
	CHECK(cvars["bxt_camera_auto_when"] == "0");
	Command("bxt_camera_follow", { "player", "behind" });
	wait(5);
	CHECK(name() == "behind");
	all("3");
	Command("bxt_camera_select", { "c" });
	Command("bxt_camera_select", { "behind" });
	wait(0.5);
	CHECK(name() == "behind");
	wait(1);
	CHECK(name() == "c");
	for (const auto camera : { "a", "c" }) {
		Command("bxt_camera_select", { camera });
		Command("bxt_camera_set", { "-300", "0", "0", "0", "180" });
	}
	wait(2.5);
	CHECK(name() == "behind");
	wait(5);
	CHECK(name() == "behind");
	// One that looks at the player turns to them.
	Command("bxt_camera_select", { "a" });
	Command("bxt_camera_follow", { "player" });
	Command("bxt_camera_select", { "behind" });
	wait(2.5);
	CHECK(name() == "a");

	// The moments of demos. These are saved, but not in kinds of cameras.
	all("0");
	wait(3);
	CHECK(name() == "a");
	fake.console.clear();
	Command("bxt_camera_auto_moment");
	CHECK(Printed("There's no demo now"));
	Command("bxt_camera_auto_moment", { "x" });
	CHECK(Printed("Usage: bxt_camera_auto_moment") && Printed("has no moments."));
	Command("bxt_camera_auto_moment", { "1:05" });
	Command("bxt_camera_auto_moment", { "10.5" });
	Command("bxt_camera_auto_moment", { "20" });
	CHECK(Printed("The camera \"a\" gets selected at 0:10.5, 0:20, 1:05."));
	Command("bxt_camera_select", { "b" });
	Command("bxt_camera_auto_moment", { "20" });
	CHECK(Printed("The camera \"b\" gets selected at 0:20."));
	Command("bxt_camera_select", { "a" });
	Command("bxt_camera_save_kind", { "with moments" });
	Command("bxt_camera_save_all");
	Command("bxt_camera_auto_moment_remove", { "all" });
	const std::string own = cvars["bxt_camera_auto_lost"];
	cvars["bxt_camera_auto_lost"] = "7";
	cvars["bxt_camera_select_time"] = "3";
	DrawFrame();
	fake.console.clear();
	Command("bxt_camera_load_all");
	DrawFrame();
	CHECK(cvars["bxt_camera_auto_lost"] == own && cvars["bxt_camera_select_time"] == "0");
	Command("bxt_camera_auto_moment_remove", { "0:10" });
	CHECK(Printed("The camera \"a\" gets selected at 1:05."));
	fake.console.clear();
	Command("bxt_camera_auto_moment_remove", { "30" });
	CHECK(Printed("Usage: bxt_camera_auto_moment_remove"));
	fake.console.clear();
	Command("bxt_camera_add_kind", { "with moments" });
	Command("bxt_camera_auto_moment_remove", { "all" });
	Command("bxt_camera_auto_moment", { "x" });
	CHECK(!Printed("gets selected at"));
	Command("bxt_camera_remove_kind", { "with moments" });

	// The page in the menu.
	const auto key = [](int key) {
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 1);
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 0);
		fake.drawn.clear(); fake.selected.clear();
		DrawFrame();
	};
	const auto drawn = [](const char* text) { return fake.drawn.find(text) != std::string::npos; };
	Command("bxt_camera_select", { "a" });
	key('z'); // The last key before it would close it.
	Command("bxt_camera_menu");
	key('a');
	CHECK(drawn("- Automatic switching") && IsSelected("Auto switching") && IsSelected("a") && drawn("Include in auto") && drawn("On"));
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_auto"] == "0");
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_auto"] == "1");
	key(K_DOWNARROW);
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_auto_when"] == "1" && drawn("The time starts when this camera gets selected."));
	CHECK(drawn("It stops at \"b\""));
	CHECK(drawn("Seconds"));
	// The buttons for the defaults are for following, and these settings have their own rows.
	cvars["bxt_camera_follow_distance"] = "222";
	// The long name doesn't fit on this small screen.
	GoToName(key, [](const std::string&) { return fake.selected.find("|Default for") != std::string::npos; }, "Default for new cameras");
	const std::string before = cvars["bxt_camera_default_auto_when"];
	key(K_ENTER);
	// The first click only asks.
	CHECK(cvars["bxt_camera_default_auto_when"] == before && drawn("Click again"));
	key(K_ENTER);
	CHECK(cvars["bxt_camera_default_auto_when"] == "1" && cvars["bxt_camera_default_distance"] == "150");
	cvars["bxt_camera_default_auto_when"] = "0";
	GoToName(key, IsSelected, "Default settings");
	key(K_ENTER);
	CHECK(cvars["bxt_camera_auto_when"] == "0" && cvars["bxt_camera_follow_distance"] == "222");
	GoToName(key, IsSelected, "At 1:05");
	key(K_ENTER);
	CHECK(!drawn("At 1:05"));
	// The key closes this part again, and Enter opens it.
	key('a');
	CHECK(drawn("+ Automatic switching") && IsSelected("+ Automatic switching") && !drawn("Auto switching") && IsSelected("a"));
	key(K_ENTER);
	CHECK(drawn("- Automatic switching"));
	key(K_LEFTARROW);
	CHECK(drawn("+ Automatic switching"));
	key(K_LEFTARROW);
	CHECK(drawn("+ Automatic switching"));
	// The default settings have them too.
	key('o');
	GoToName(key, IsSelected, "    Automatic switc...", K_PGUP, K_PGDN);
	GoToName(key, IsSelected, "Next camera comes");
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_default_auto_when"] == "1" && drawn("Seconds") && drawn("Only new cameras start with this."));
	key(K_LEFTARROW);
	CHECK(cvars["bxt_camera_default_auto_when"] == "0" && !drawn("Seconds"));
	key('o');
	key('x');
	CHECK(IsSelected("Cameras") && IsSelected("b"));
	Command("bxt_camera_menu");
	cvars["bxt_camera_default_auto_seconds"] = "5";
	params.frametime = old_time;
	RemoveCameras();
}

// The way between the points, without the game.
static void TestPathPoints()
{
	const auto point = [](double time, float x, float yaw = 0, float fov = 90) { return PathPoint{ { { x, 0, 0 }, { 0, yaw, 0 } }, fov, time }; };
	Path path;
	CHECK(path.Add(point(0, 0, 170)) == 0 && path.Add(point(10, 1000, -170, 50)) == 1);
	const auto x = [&](double time, bool round = false) { return path.At(time, round).place.origin.x; };
	CHECK(x(-5) == 0 && x(0) == 0 && x(10) == 1000 && x(20) == 1000 && Near(x(5), 500));
	// It starts and stops softly, and turns the shorter way around.
	CHECK(x(0.1) < 5 && x(9.9) > 995);
	const auto middle = path.At(5, false);
	CHECK(Near(std::abs(middle.place.angles.y), 180) && Near(middle.fov, 70));
	// In the middle, with the same time as before, and at the end.
	CHECK(path.Add(point(5, 500)) == 1 && path.Add(point(5.02, 600)) == 1 && path.points.size() == 3 && path.points[1].time == 5);
	CHECK(path.Add(point(15, 1000)) == 3 && path.current == 3);
	// There are no jumps, also in how fast it goes, and it goes through the points.
	double last = 0, last_speed = 0, most = 0, change = 0;
	for (int i = 1; i <= 1500; ++i) {
		const double now = x(i * 0.01), speed = (now - last) * 100;
		most = std::max(most, std::abs(speed));
		change = std::max(change, std::abs(speed - last_speed));
		last = now;
		last_speed = speed;
	}
	CHECK(most < 300 && change < 3 && Near(x(5), 600));
	// Two points at the same place: the camera stands still, and doesn't go past it.
	for (double time = 10; time <= 15; time += 0.1)
		CHECK(Near(x(time), 1000));
	CHECK(x(9.9) <= 1000);

	path = {};
	path.Add(point(0, 0));
	path.Add(point(3, 100));
	path.Add(point(5, 200));
	path.Add(point(8, 0));
	CHECK(path.Closed());
	CHECK(std::abs(x(0.01)) < 0.01 && std::abs(x(0.01, true)) < std::abs(x(0.01)) + 2);
	path.points[1].place.origin.y = path.points[2].place.origin.y = 100;
	const auto y = [&](double time, bool round) { return path.At(time, round).place.origin.y; };
	path.points[1].place.origin.x = -100;
	// Around and around, it's as fast at the end as at the start.
	const double ends = x(8, true) - x(7.99, true), starts = x(0.01, true) - x(0, true);
	CHECK(ends < -0.1 && std::abs(ends - starts) < 0.05 && std::abs(y(0.01, false)) < 0.01);
	path.SetSeconds(1, 4);
	CHECK(path.points[1].time == 4 && path.points[2].time == 6 && path.points[3].time == 9);
	path.Remove(1);
	CHECK(path.points.size() == 3 && path.points[1].time == 2 && path.points[2].time == 5);
	path.Remove(0);
	CHECK(path.points[0].time == 0 && path.points[1].time == 3);
	path.demo = true;
	path.Remove(0);
	CHECK(path.points[0].time == 3 && path.current == 0 && !path.Closed());
}

static void TestPath(const std::filesystem::path& file)
{
	std::filesystem::remove(file);
	auto& cvars = fake.cvars;
	demo_playing = 0;
	RemoveCameras();
	const auto old_time = params.frametime;
	params.frametime = 0.1f;
	const auto old_level = fake.level;
	fake.level = "maps/c1a0.bsp";
	const auto wait = [](double seconds) {
		for (int i = 0; i < static_cast<int>(seconds * 10 + 0.5); ++i)
			DrawFrame();
	};
	const auto printed = [](const char* text) {
		const bool same = Printed(text);
		fake.console.clear();
		return same;
	};
	const auto at = [](float x) { return std::abs(drawn_origins.at(1) - x) < 1; };
	const auto set = [](const char* x) { Command("bxt_camera_set", { x, "0", "0", "0", "0" }); };
	fake.console.clear();
	Command("bxt_camera_path_add");
	CHECK(printed("There's no camera on this map"));
	Command("bxt_camera_add", { "a" });
	DrawFrame();
	Command("bxt_camera_path");
	CHECK(printed("needs a point"));
	set("0");
	Command("bxt_camera_path_add");
	CHECK(printed("Point 1 is here. Fly the camera"));
	Command("bxt_camera_path_play");
	CHECK(printed("needs at least two points"));
	set("1000");
	Command("bxt_camera_path_add", { "4" });
	CHECK(printed("Point 2: 4 seconds after point 1."));
	set("1000");
	cvars["bxt_camera_fov"] = "60";
	Command("bxt_camera_path_add");
	CHECK(printed("Point 3: 3 seconds after point 2."));
	Command("bxt_camera_path_add", { "x" });
	CHECK(printed("Usage: bxt_camera_path_add"));
	wait(2);
	CHECK(at(1000));

	// It only moves in this game, and not while it's paused.
	Command("bxt_camera_path_play");
	DrawFrame();
	CHECK(at(0));
	wait(2);
	CHECK(at(500) && seen_fov == 90);
	params.paused = 1;
	wait(1);
	CHECK(at(500));
	params.paused = 0;
	wait(3);
	CHECK(at(1000));
	wait(3);
	CHECK(at(1000));
	fake.console.clear();
	Command("bxt_camera_list");
	CHECK(printed("path with 3 points"));
	// The line is only in the player's view.
	const auto draws = [] {
		fake.lines.clear();
		fake.events[BXT_EVENT_WORLD](nullptr, "", nullptr);
		return fake.lines.size();
	};
	cvars["bxt_camera_cones"] = "0";
	CHECK(draws() == 3 && fake.lines[0].size() == 2 * 16 * 6 && fake.lines[0][0] == 0 && fake.lines[0].end()[-3] == 1000);
	cvars["bxt_camera_path_show"] = "0";
	CHECK(draws() == 0);
	// The cones of the cameras. At the last point it has 60 degrees, and the screen is 4:3.
	cvars["bxt_camera_cones"] = "1";
	CHECK(draws() == 1 && fake.lines[0].size() == 22 * 6);
	const auto& cone = fake.lines[0];
	const Vec3 side{ cone[3] - cone[0], cone[4] - cone[1], cone[5] - cone[2] };
	CHECK(cone[0] == 1000 && std::abs(std::sqrt(side.x * side.x + side.y * side.y + side.z * side.z) - 64) < 0.01f
		&& std::abs(side.y / side.x) > 0.57f && std::abs(side.y / side.x) < 0.58f
		&& std::abs(std::abs(side.z / side.y) - 0.75f) < 0.001f);
	// Until the walls, and with the line from the middle. This level has none, so they end far away.
	cvars["bxt_camera_ray"] = "1";
	CHECK(draws() == 1 && fake.lines[0].size() == (22 + 3) * 6);
	const auto& ray = fake.lines[0];
	CHECK(ray[22 * 6] == 1000 && std::hypot(ray[22 * 6 + 3] - 1000, ray[22 * 6 + 4] - ray[22 * 6 + 1]) > 10000);
	cvars["bxt_camera_ray"] = "0";
	cvars["bxt_camera_cones_long"] = "1";
	CHECK(draws() == 1 && fake.lines[0].size() == (22 + 4 + 4 * 24) * 6);
	const auto& view_lines = fake.lines[0];
	const float* const edge = &view_lines[22 * 6];
	CHECK(edge[0] == 1000 && std::abs(edge[4] - edge[1]) / std::abs(edge[3] - edge[0]) > 0.57f
		&& std::abs(edge[4] - edge[1]) / std::abs(edge[3] - edge[0]) < 0.58f);
	// The outline is closed.
	CHECK(std::equal(edge + 3, edge + 6, view_lines.end() - 3));
	cvars["bxt_camera_cones_long"] = "0";
	Command("bxt_camera_add", { "other" });
	DrawFrame();
	CHECK(draws() == 1 && fake.lines[0].size() == 22 * 6);
	cvars["bxt_camera_cones"] = "2";
	CHECK(draws() == 2 && fake.lines[0][0] == 1000 && fake.lines[1][0] != 1000);
	cvars["bxt_camera_hide_hud"] = "1";
	CHECK(draws() == 0);
	cvars["bxt_camera_hide_hud"] = "0";
	Command("bxt_camera_follow", { "player", "behind" });
	Command("bxt_camera_next");
	CHECK(draws() == 1);
	Command("bxt_camera_next");
	Command("bxt_camera_remove");
	cvars["bxt_camera_cones"] = "0";
	cvars["bxt_camera_path_show"] = "1";
	// The camera's picture only has it if the player wants that, and a video never.
	const auto in_picture = [] {
		fake_drawing.level.clear();
		DrawFrame();
		return fake_drawing.level.size();
	};
	CHECK(in_picture() == 0);
	cvars["bxt_camera_path_show_in_picture"] = "1";
	CHECK(in_picture() == 3 && fake_drawing.level[0].vertices.size() == 2 * 16 * 6);
	cvars["bxt_camera_hide_hud"] = "1";
	CHECK(in_picture() == 0);
	cvars["bxt_camera_hide_hud"] = "0";
	Command("bxt_camera_record", { "path" });
	fake_video.steps.clear();
	CHECK(in_picture() == 3);
	const auto take = std::find(fake_video.steps.begin(), fake_video.steps.end(), "take");
	CHECK(std::count(fake_video.steps.begin(), fake_video.steps.end(), "lines") == 1 && take != fake_video.steps.end() && take[1] == "lines");
	cvars["bxt_camera_path_show_in_picture"] = "0";
	fake_video.steps.clear();
	CHECK(in_picture() == 0 && std::count(fake_video.steps.begin(), fake_video.steps.end(), "take") == 1);
	Command("bxt_camera_record");
	Command("bxt_camera_path_play");
	wait(8);

	// The speed, stopping, and starting again at the end.
	cvars["bxt_camera_path_speed"] = "2";
	Command("bxt_camera_path_play");
	wait(1.1);
	CHECK(at(500));
	Command("bxt_camera_path_stop");
	wait(1);
	CHECK(at(500));
	cvars["bxt_camera_path_speed"] = "1";
	cvars["bxt_camera_path_repeat"] = "1";
	Command("bxt_camera_path_play");
	wait(9.1);
	CHECK(at(500));
	cvars["bxt_camera_path_repeat"] = "0";
	// Changing the points.
	fake.console.clear();
	Command("bxt_camera_path_time", { "2", "2" });
	CHECK(printed("Point 2: 2 seconds after point 1."));
	Command("bxt_camera_path_time", { "1", "2" });
	CHECK(printed("Usage: bxt_camera_path_time <point> <seconds after"));
	Command("bxt_camera_path_go", { "3" });
	DrawFrame();
	CHECK(at(1000) && cvars["bxt_camera_fov"] == "60");
	set("2000");
	Command("bxt_camera_path_set", { "3" });
	CHECK(printed("Point 3 is here now."));
	for (const auto number : { "0", "4", "x" }) {
		Command("bxt_camera_path_go", { number });
		CHECK(printed("Usage: bxt_camera_path_go"));
	}
	Command("bxt_camera_path");
	CHECK(printed("1. Start, at 0 0 0, field of view 90\n2. 2 seconds after point 1, at 1000 0 0, field of view 90\n3. 3 seconds after point 2, at 2000 0 0, field of view 60"));
	Command("bxt_camera_lock");
	Command("bxt_camera_path_add");
	Command("bxt_camera_path_clear");
	CHECK(printed("is locked"));
	Command("bxt_camera_path_play");
	wait(1.1);
	CHECK(drawn_origins[1] > 100 && drawn_origins[1] < 900);
	Command("bxt_camera_lock");

	// It's saved with the camera. After selecting the camera, it starts by itself, and the next one can come at its end.
	Command("bxt_camera_save_all");
	Command("bxt_camera_path_clear");
	CHECK(printed("has no campath now"));
	Command("bxt_camera_load_all");
	Command("bxt_camera_path");
	CHECK(printed("3. 3 seconds after point 2, at 2000 0 0, field of view 60"));
	cvars["bxt_camera_auto_when"] = "4";
	Command("bxt_camera_add", { "b" });
	set("-500");
	wait(6);
	CHECK(at(-500));
	fake.console.clear();
	Command("bxt_camera_select", { "a" });
	wait(4.5);
	CHECK(drawn_origins[1] > 1000 && drawn_origins[1] < 2000);
	wait(1);
	CHECK(at(-500));
	Command("bxt_camera_status");
	CHECK(printed("\"a\" to \"b\" (end of its path)"));
	Command("bxt_camera_select", { "a" });
	cvars["bxt_camera_auto_when"] = "0";
	cvars["bxt_camera_path_start"] = "0";
	Command("bxt_camera_select", { "b" });
	DrawFrame();
	Command("bxt_camera_select", { "a" });
	const float stands = (DrawFrame(), drawn_origins[1]);
	wait(1);
	CHECK(at(stands));
	// The game loads a level.
	cvars["bxt_camera_path_start"] = "1";
	Detour<void __cdecl()>("client:HUD_VidInit")();
	DrawFrame();
	CHECK(at(0));
	// A camera that moves behind the player can't have one, but one that looks at them can.
	Command("bxt_camera_follow", { "player" });
	Command("bxt_camera_path_play");
	wait(2.1);
	CHECK(at(1000));
	Command("bxt_camera_follow", { "player", "behind" });
	fake.console.clear();
	Command("bxt_camera_path_play");
	CHECK(printed("can't move along a campath"));
	CHECK(draws() == 0);
	RemoveCameras();
	cvars["bxt_camera_cones"] = "2";

	// The page in the menu.
	const auto key = [](int key) {
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 1);
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 0);
		fake.drawn.clear(); fake.selected.clear();
		DrawFrame();
	};
	const auto drawn = [](const char* text) { return fake.drawn.find(text) != std::string::npos; };
	Command("bxt_camera_add", { "m" });
	set("0");
	key('q'); // The last key before it would close it.
	Command("bxt_camera_menu");
	key(K_TAB);
	CHECK(IsSelected("Campath") && IsSelected("m") && drawn("None yet") && drawn("New point after"));
	key(K_INS);
	CHECK(drawn("Point 1 is here.") && drawn("Start"));
	set("100");
	key(K_INS);
	CHECK(drawn("Point 2: 3 seconds after point 1.") && drawn("Seconds to point 2") && drawn("Move point 2"));
	set("200");
	key(K_HOME);
	CHECK(drawn("Point 2 is here now."));
	set("100");
	key(K_HOME);
	for (int i = 0; i < 4; ++i)
		key(K_DOWNARROW);
	key(K_RIGHTARROW);
	CHECK(drawn("Seconds to point 23.1"));
	for (int i = 0; i < 2; ++i)
		key(K_DOWNARROW);
	CHECK(drawn("> Point 23.1 seconds after point 1"));
	for (int i = 0; i < 3; ++i)
		key(K_UPARROW);
	key(K_UPARROW);
	key(K_UPARROW);
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_auto_when"] == "4" && drawn("Next camera comes"));
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_auto_when"] == "0" && cvars["bxt_camera_path_repeat"] == "1" && drawn("Starts again"));
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_path_repeat"] == "0" && drawn("Play campath"));
	key('g');
	CHECK(drawn("Stop campath"));
	key('g');
	key('z');
	CHECK(drawn("Removed point 2.") && !drawn("Point 2"));
	key('o');
	GoToName(key, IsSelected, "Campath", K_PGUP, K_PGDN);
	CHECK(drawn("Lines in the picture"));
	key(K_DOWNARROW);
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_path_show_in_picture"] == "1");
	key(K_TAB);
	CHECK(IsSelected("Cameras") && IsSelected("m"));
	Command("bxt_camera_path_menu");
	DrawFrame();
	Command("bxt_camera_path_clear");
	key(K_F1);
	CHECK(IsSelected("Campath") && IsSelected("m") && drawn("None yet"));
	Command("bxt_camera_path_menu");
	fake.drawn.clear(); fake.selected.clear();
	DrawFrame();
	CHECK(!drawn("Search"));
	// The command for the menu opens the tab for cameras, also from another one.
	Command("bxt_camera_path_menu");
	Command("bxt_camera_menu");
	DrawFrame();
	CHECK(IsSelected("Cameras") && IsSelected("m"));
	Command("bxt_camera_menu");
	fake.drawn.clear(); fake.selected.clear();
	DrawFrame();
	CHECK(!drawn("Search"));
	cvars["bxt_camera_path_show_in_picture"] = "0";
	RemoveCameras();
	fake.level = old_level;
	params.frametime = old_time;
	std::filesystem::remove(file);
}

// With the time of a demo.
static void TestDemoPath()
{
	auto& cvars = fake.cvars;
	const auto add_text = Detour<void __cdecl(const char*)>("engine:Cbuf_AddText");
	const std::filesystem::path folder = "demos for the tests";
	std::filesystem::create_directory(folder);
	WriteDemo(folder / "path.dem", true);
	RemoveCameras();
	const auto old_time = params.frametime;
	params.frametime = 0.01f;
	add_text("playdemo path\n");
	// This level starts at 10 seconds.
	const auto run = [](double seconds) {
		for (int i = 0; i < static_cast<int>(seconds * 100 + 0.5); ++i)
			DemoFrame();
	};
	const auto start = [](bool second) {
		fake.level = second ? "maps/tl_b.bsp" : "maps/tl_a.bsp";
		demo_start = second ? 1 : 100;
		StartDemo();
	};
	// Going back starts the demo again, and then it goes through the first level.
	const auto back = [&](double time) {
		CHECK(fake.ran == "playdemo \"path\"");
		add_text(fake.ran.c_str());
		start(false);
		for (int i = 0; i < 3000 && (demo_start == 100 || std::abs(client_time - time) > 0.05); ++i) {
			DemoFrame();
			if (demo_start == 100 && client_time >= 109)
				start(true);
		}
		run(0.1);
		CHECK(std::abs(client_time - time) < 0.05);
	};
	const auto until = [&](double time) {
		for (int i = 0; i < 1000 && client_time < time; ++i)
			DemoFrame();
	};
	// The view needs real time to get there after the player put the camera somewhere else.
	const auto place = [] {
		const auto old = std::exchange(fake.console, "");
		Command("bxt_camera_list");
		const auto text = std::exchange(fake.console, old);
		const auto selected = text.find("(selected)");
		return std::stof(text.substr(text.rfind(" at ", selected) + 4));
	};
	const auto at = [&](float x) { return std::abs(place() - x) < 3; };
	const auto set = [](const char* x) { Command("bxt_camera_set", { x, "0", "0", "0", "0" }); };
	start(true);
	until(3);
	Command("bxt_camera_add", { "a" });
	Command("bxt_camera_demo_pause");
	set("0");
	fake.console.clear();
	Command("bxt_camera_path_add");
	CHECK(Printed("Point 1 is here. Let the demo go on"));
	set("50");
	Command("bxt_camera_path_add");
	CHECK(Printed("Point 1 is here now. Let the demo go on"));
	set("0");
	Command("bxt_camera_path_add");
	Command("bxt_camera_demo_pause");
	until(5);
	Command("bxt_camera_demo_pause");
	set("400");
	Command("bxt_camera_path_add");
	CHECK(Printed("Point 2: At 0:14"));
	// It stays where the player puts it until the demo goes on.
	run(0.5);
	CHECK(at(400));
	set("700");
	run(0.5);
	CHECK(at(700));
	Command("bxt_camera_demo_pause");
	run(1.5);
	CHECK(at(400));

	// To another place in the demo, also while it's paused.
	Command("bxt_camera_demo_pause");
	fake.ran.clear();
	Command("bxt_camera_demo_goto", { "13" });
	back(4);
	CHECK(std::abs(place() - 200) < 15);
	fake.ran.clear();
	Command("bxt_camera_path_go", { "1" });
	back(3);
	CHECK(at(0));
	// It moves evenly while the demo plays.
	Command("bxt_camera_demo_pause");
	run(0.2);
	float last = place(), last_step = 0, most = 0;
	for (int i = 0; i < 150; ++i) {
		DemoFrame();
		const float step = place() - last;
		if (i > 0)
			most = std::max(most, std::abs(step - last_step));
		last = place();
		last_step = step;
	}
	CHECK(last > 300 && last < 400 && most <= 1);
	// Without the path, and back on it.
	Command("bxt_camera_path_stop");
	run(0.3);
	CHECK(at(last));
	Command("bxt_camera_path_play");
	run(1);
	CHECK(at(400));
	fake.console.clear();
	Command("bxt_camera_path_time", { "2", "0:12" });
	CHECK(Printed("Another point already has this time."));
	Command("bxt_camera_path_time", { "2", "0:18" });
	CHECK(Printed("Point 2: At 0:18."));
	run(0.1);
	CHECK(place() < 390);

	// The next camera comes when the demo gets to the last point.
	cvars["bxt_camera_auto_when"] = "4";
	Command("bxt_camera_add", { "b" });
	set("-500");
	Command("bxt_camera_select", { "a" });
	until(8.9);
	CHECK(!at(-500));
	until(9.2);
	CHECK(at(-500));
	RemoveCameras();
	std::filesystem::remove_all(folder);
	add_text("playdemo test\n");
	fake.level = "maps/c1a0.bsp";
	demo_start = 100;
	StartDemo();
	run(0.2);
	params.frametime = old_time;
	demo_playing = 0;
}

// The files, without the game.
static void TestSaveFiles(const std::filesystem::path& folder)
{
	namespace fs = std::filesystem;
	using To = Belongs::To;
	fs::remove_all(folder);
	const auto demos = folder / "game";
	fs::create_directories(demos / "runs/easy");
	WriteDemo(demos / "runs/easy/run_1.dem", true);
	WriteDemo(demos / "alone.dem", true);
	Saves files(folder / "saves", [&](const std::string& name) { return demos / (name + ".dem"); });
	CHECK(files.All().empty() && !files.ForStart({ {}, "c1a0" }));

	for (const auto name : { "", "a/b", "..", "a:b", " a", "a ", "a.", "a\"b", "a*", "con" })
		CHECK(!Saves::ValidName(name));
	CHECK(files.Write({ { {}, "c9" }, "v1.2 (new)", { SavedCamera() } }) && files.All().front().name == "v1.2 (new)");
	fs::remove_all(folder / "saves");
	CHECK(Saves::ValidName("Long jump") && Saves::ValidName("v1.2 (new)"));

	SavedCamera camera;
	camera.map = "c1a0";
	camera.name = "door";
	camera.values[0] = 5;
	camera.values[5] = 90;
	const SavePlace map{ {}, "c1a0" }, demo{ { To::DEMO, "runs/easy/run_1" }, "" }, whole{ { To::FOLDER, "runs/easy" }, "" };
	CHECK(files.Write({ map, "Long jump", { camera } }));
	CHECK(files.Write({ demo, "Showcase", { camera, camera } }));
	CHECK(files.Write({ whole, "Whole run", { camera } }));
	CHECK(fs::exists(folder / "saves/maps/c1a0/Long jump.txt") && fs::exists(folder / "saves/demos/Showcase/cameras.txt"));
	CHECK(fs::exists(folder / "saves/folders/Whole run/all cameras.txt") && fs::exists(folder / "saves/folders/Whole run/maps/c1a0.txt"));
	CHECK(files.DefaultName(demo) == "easy_run_1" && files.DefaultName(whole) == "easy");
	CHECK(files.DefaultName({ { To::DEMO, "alone" }, "" }) == "alone" && files.DefaultName({ { To::FOLDER, "" }, "" }) == "All demos");
	CHECK(files.All().size() == 3);
	const auto read = files.Find(map, "long JUMP");
	CHECK(read && read->loads && read->cameras.size() == 1 && read->cameras[0].values[0] == 5 && read->cameras[0].name == "door");
	CHECK(!files.Find(whole, "Long jump") && files.In(demo).size() == 1);

	// Only one of them loads by itself.
	CHECK(files.Write({ map, "Other", { camera } }));
	CHECK(files.ForStart(map)->name == "Other" && !files.Find(map, "Long jump")->loads);
	CHECK(files.SetLoads(*files.Find(map, "Long jump"), true));
	CHECK(files.ForStart(map)->name == "Long jump" && !files.Find(map, "Other")->loads);
	CHECK(files.SetLoads(*files.Find(map, "Long jump"), false) && !files.ForStart(map));

	// Another name, also one with other letters only.
	CHECK(files.Rename(*files.Find(map, "Other"), "OTHER") && files.Find(map, "other")->name == "OTHER");
	CHECK(files.Rename(*files.Find(map, "OTHER"), "Third") && !files.Find(map, "Other") && files.Find(map, "Third"));

	// A save for another demo can't take the name of one that's there.
	const SavePlace same{ { To::DEMO, "other/run_1" }, "" };
	CHECK(files.Taken(same, "Showcase") && !files.Taken(demo, "Showcase") && !files.Write({ same, "Showcase", { camera } }));
	CHECK(files.DefaultName(same) == "other_run_1" && files.Write({ same, "other_run_1", { camera } }));
	CHECK(files.FolderOf(same) != files.FolderOf(demo) && files.Find(demo, "Showcase")->cameras.size() == 2);

	// Only demos in a folder are copied, and only once.
	CHECK(files.CopyDemo("runs/easy/run_1", "Showcase") && fs::exists(folder / "saves/demos/Showcase/run_1.dem") && fs::exists(demos / "runs/easy/run_1.dem"));
	CHECK(files.Write({ { { To::DEMO, "alone" }, "" }, "One", { camera } }) && files.CopyDemo("alone", "One"));
	CHECK(!fs::exists(files.DemoCopy("alone")));
	CHECK(files.DemoFound("runs/easy/run_1"));
	const auto size = fs::file_size(demos / "runs/easy/run_1.dem");
	fs::remove_all(demos / "runs");
	CHECK(!files.DemoFound("runs/easy/run_1") && files.PutDemoBack("runs/easy/run_1"));
	CHECK(fs::file_size(demos / "runs/easy/run_1.dem") == size);
	// It never replaces another one.
	std::ofstream(demos / "runs/easy/run_1.dem") << "another one";
	files.PutDemoBack("runs/easy/run_1");
	CHECK(fs::file_size(demos / "runs/easy/run_1.dem") == 11);

	// The saves stay with a demo that gets another name.
	CHECK(files.MoveDemo("runs/easy/run_1", "runs/easy/best"));
	CHECK(files.In(demo).empty() && files.In({ { To::DEMO, "runs/easy/best" }, "" }).size() == 1);

	// The cameras of one map and the file with all of them say the same.
	auto other = camera;
	other.map = "c1a1";
	other.name = "lab";
	CHECK(files.Write({ whole, "Whole run", { camera, other } }));
	const auto maps = folder / "saves/folders/Whole run/maps", main = folder / "saves/folders/Whole run/all cameras.txt";
	CHECK(fs::exists(maps / "c1a1.txt"));
	const auto read_text = [](const fs::path& file) {
		std::ifstream stream(file);
		return std::string(std::istreambuf_iterator<char>(stream), {});
	};
	const auto edit = [&](const fs::path& file, const std::string& from, const std::string& to) {
		auto text = read_text(file);
		const auto at = text.find(from);
		if (at == std::string::npos)
			return false;
		std::ofstream(file) << text.replace(at, from.size(), to);
		fs::last_write_time(file, fs::file_time_type::clock::now() + std::chrono::seconds(2));
		return true;
	};
	CHECK(edit(maps / "c1a1.txt", "lab", "roof"));
	auto synced = files.Find(whole, "Whole run");
	CHECK(synced && synced->cameras.size() == 2 && read_text(main).find("roof") != std::string::npos);
	CHECK(read_text(main).find("door") != std::string::npos);
	CHECK(edit(main, "roof", "hall"));
	files.In(whole);
	CHECK(read_text(maps / "c1a1.txt").find("hall") != std::string::npos);
	// A map without cameras loses its file, and a missing one comes back.
	CHECK(files.Write({ whole, "Whole run", { camera } }) && !fs::exists(maps / "c1a1.txt"));
	fs::remove(maps / "c1a0.txt");
	CHECK(files.In(whole).size() == 1 && fs::exists(maps / "c1a0.txt"));

	// The saves of demos and folders from version 2.52.
	const auto before = folder / "before";
	fs::create_directories(before / "demos/run_1");
	fs::create_directories(before / "folders/runs/easy");
	WriteDemo(before / "demos/run_1/run_1.dem", true);
	std::ofstream(before / "demos/run_1/Cameras.txt") << "for demo \"runs/easy/run_1\"\nloads 1\nc1a0 door 1 2 3 4 5 60\n";
	std::ofstream(before / "demos/run_1/Autosave.txt") << "for demo \"runs/easy/run_1\"\nfrom \"Cameras\"\nc1a0 changed 1 2 3 4 5 60\n";
	std::ofstream(before / "folders/runs/easy/Old.txt") << "for folder \"runs/easy\"\nloads 0\nc1a0 old 1 2 3 4 5 60\n";
	std::ofstream(before / "folders/runs/easy/Good.txt") << "for folder \"runs/easy\"\nloads 1\nc1a0 good 1 2 3 4 5 60\n";
	Saves newer(before, [&](const std::string& name) { return demos / (name + ".dem"); });
	CHECK(newer.Upgrade());
	const auto moved = newer.In(demo);
	CHECK(moved.size() == 2 && newer.Find(demo, "easy_run_1") && newer.Find(demo, Saves::AUTOMATIC)->from == "easy_run_1");
	CHECK(fs::exists(before / "demos/easy_run_1/cameras.txt") && fs::exists(before / "demos/easy_run_1/run_1.dem"));
	CHECK(newer.In(whole).size() == 1 && newer.Find(whole, "easy")->cameras.front().name == "good");
	CHECK(fs::exists(before / "folders/easy/maps/c1a0.txt") && fs::exists(before / "folders/runs/easy/Old.txt"));
	CHECK(fs::exists(before / "demos/run_1/Cameras (2.52).txt") && newer.All().size() == 3);
	// Only once.
	fs::remove_all(before / "folders/easy");
	CHECK(newer.Upgrade() && newer.In(whole).empty());

	// Files that the player made or broke.
	fs::create_directories(folder / "saves/maps/c2a1");
	std::ofstream(folder / "saves/maps/c2a1/mine.txt") << "c2a1 lab 1 2 3 4 5 60\nwhat is this\nc2a1 broken 1 2\n";
	std::ofstream(folder / "saves/maps/c2a1/empty.txt");
	std::ofstream(folder / "saves/maps/c2a1/notes.md") << "notes";
	const auto mine = files.Find({ {}, "c2a1" }, "mine");
	CHECK(mine && mine->cameras.size() == 1 && mine->cameras[0].name == "lab");

	// The old file, once.
	const auto old = folder / "cameras.txt";
	std::ofstream(old) << "c3a1 one 1 2 3 4 5 60\nc3a1 two 1 2 3 4 5 60\nc3a2 three 1 2 3 4 5 60 demo \"runs/x\"\n";
	Saves later(folder / "later", [&](const std::string& name) { return demos / (name + ".dem"); });
	CHECK(later.TakeOver(SavedCameras(old)) && fs::exists(old));
	CHECK(later.All().size() == 2 && later.ForStart({ {}, "c3a1" })->cameras.size() == 2);
	CHECK(later.ForStart({ { To::DEMO, "runs/x" }, "" }).has_value());
	fs::remove(later.ForStart({ {}, "c3a1" })->file);
	CHECK(later.TakeOver(SavedCameras(old)) && later.All().size() == 1);

	// A file in place of the folder.
	std::ofstream(folder / "file") << "x";
	Saves nowhere(folder / "file", [](const std::string&) { return fs::path(); });
	CHECK(!nowhere.Write({ map, "x", { camera } }) && nowhere.All().empty());
	fs::remove_all(folder);
}

// The cameras of the map where the player is.
static std::string ListText()
{
	fake.console.clear();
	Command("bxt_camera_list");
	return fake.console;
}

static int CameraCount()
{
	const auto text = ListText();
	return text.find("1. ") == std::string::npos ? 0 : static_cast<int>(std::count(text.begin(), text.end(), '\n')) - 1;
}

static bool Listed(const char* text)
{
	return ListText().find(text) != std::string::npos;
}

static void GoToMap(const char* map)
{
	demo_playing = 0;
	fake.level = std::string("maps/") + map + ".bsp";
	Detour<void __cdecl()>("client:HUD_VidInit")();
	DrawFrame();
}

static void TestSaved()
{
	auto& cvars = fake.cvars;
	// Maps that no other test uses.
	GoToMap("s1");
	const SavePlace here{ {}, "s1" };
	CHECK(CameraCount() == 0);
	Command("bxt_camera_save", { "nothing" });
	CHECK(Printed("There are no cameras to save."));
	Command("bxt_camera_add", { "one" });
	Command("bxt_camera_set", { "-1.5", "2", "3", "4", "5" });
	cvars["bxt_camera_fov"] = "45";
	cvars["bxt_camera_follow_distance"] = "300";
	cvars["bxt_camera_follow_steady"] = "0.5";
	Command("bxt_camera_add", { "two" });
	cvars["bxt_camera_follow_smooth"] = "0.125";
	Command("bxt_camera_follow", { "player", "behind" });
	fake.console.clear();
	Command("bxt_camera_save", { "Long", "jump" });
	CHECK(Printed("Saved \"Long jump\" for the map s1."));
	auto save = saves->Find(here, "Long jump");
	CHECK(save && save->loads && save->cameras.size() == 2 && save->cameras[0].name == "one" && save->cameras[0].values[0] == -1.5
		&& save->cameras[0].settings.at("distance") == 300 && save->cameras[1].follow && UsedSave() == "Long jump" && !SetupChanged());
	fake.console.clear();
	Command("bxt_camera_save");
	Command("bxt_camera_save", { "a\"b" });
	Command("bxt_camera_save", { "autosave" });
	CHECK(Printed("Usage: bxt_camera_save") && Printed("This name can't be used."));

	// What is changed after that goes to the automatic save, and not into this one.
	const auto wait = [] {
		for (int i = 0; i < 3; ++i) {
			std::this_thread::sleep_for(std::chrono::milliseconds(1050));
			DrawFrame();
		}
	};
	Command("bxt_camera_select", { "two" });
	DrawFrame();
	wait();
	CHECK(!saves->Find(here, Saves::AUTOMATIC) && !SetupChanged());
	Command("bxt_camera_remove");
	wait();
	auto automatic = saves->Find(here, Saves::AUTOMATIC);
	CHECK(automatic && automatic->loads && automatic->cameras.size() == 1 && automatic->from == "Long jump" && SetupChanged());
	CHECK(saves->Find(here, "Long jump")->cameras.size() == 2 && saves->ForStart(here)->Automatic());

	// Loading it again brings back everything.
	fake.console.clear();
	Command("bxt_camera_load", { "long jump" });
	CHECK(Printed("Loaded \"Long jump\" for the map s1: 2 cameras."));
	CHECK(CameraCount() == 2 && !SetupChanged() && saves->ForStart(here)->name == "Long jump");
	Command("bxt_camera_select", { "one" });
	CHECK(cvars["bxt_camera_fov"] == "45" && cvars["bxt_camera_follow_distance"] == "300" && cvars["bxt_camera_follow_steady"] == "0.5");
	Command("bxt_camera_select", { "two" });
	CHECK(cvars["bxt_camera_follow_smooth"] == "0.125" && Listed("(selected), moves behind the player"));

	// A second one, and saving over the used one.
	Command("bxt_camera_add", { "three" });
	Command("bxt_camera_save", { "Second" });
	CHECK(CameraCount() == 3 && UsedSave() == "Second" && saves->ForStart(here)->name == "Second");
	Command("bxt_camera_remove");
	Command("bxt_camera_save_all");
	CHECK(saves->Find(here, "Second")->cameras.size() == 2 && saves->Find(here, "Long jump")->cameras.size() == 2);
	Command("bxt_camera_remove");
	fake.console.clear();
	Command("bxt_camera_load_all");
	CHECK(Printed("Loaded \"Second\"") && CameraCount() == 2);
	fake.console.clear();
	Command("bxt_camera_load");
	Command("bxt_camera_load", { "nope" });
	Command("bxt_camera_saves");
	CHECK(Printed("Usage: bxt_camera_load") && Printed("There's no save with the name \"nope\".")
		&& Printed("Second, for the map s1: 2 cameras, loads by itself, used now"));

	// Other maps have their own.
	GoToMap("s2");
	CHECK(CameraCount() == 0 && UsedSave().empty());
	fake.console.clear();
	Command("bxt_camera_load", { "Second" });
	Command("bxt_camera_load_all");
	CHECK(Printed("This save is for the map s1. Go to that map first.") && Printed("There's no save for the map s2.") && CameraCount() == 0);
	Command("bxt_camera_add", { "quick" });
	// Leaving the map at once also keeps it.
	GoToMap("s1");
	automatic = saves->Find({ {}, "s2" }, Saves::AUTOMATIC);
	CHECK(automatic && automatic->cameras.size() == 1 && automatic->cameras[0].name == "quick" && CameraCount() == 2);

	// A save that was there before the map started.
	SavedCamera camera;
	camera.map = "s3";
	camera.name = "ready";
	camera.values[0] = 9;
	camera.values[5] = 77;
	CHECK(saves->Write({ { {}, "s3" }, "Before", { camera } }));
	GoToMap("s3");
	CHECK(Listed("1. ready at 9 0 0, field of view 77 (selected)") && UsedSave() == "Before" && !SetupChanged());
	wait();
	CHECK(!SetupChanged() && !saves->Find({ {}, "s3" }, Saves::AUTOMATIC));
	// Other names.
	CHECK(RenameSave(*saves->Find({ {}, "s3" }, "Before"), "a/b") == "This name can't be used.");
	CHECK(RenameSave(*saves->Find({ {}, "s3" }, "Before"), "After") == "" && UsedSave() == "After");
	CHECK(SaveSetup({ {}, "s3" }, "after", false) == "There's already a save with this name.");
	CHECK(SaveSetup({ {}, "s1" }, "x", false) == "This is only possible with the map s1.");
	// The cameras stay when the save is deleted.
	CHECK(DeleteSave(*saves->Find({ {}, "s3" }, "After")) == "" && saves->In({ {}, "s3" }).empty() && CameraCount() == 1 && UsedSave().empty());
	RemoveCameras();

	// An entity that isn't there, and values that are too high.
	camera.map = "s4";
	camera.settings["height"] = 99999;
	camera.follow = Follow{};
	camera.follow->mode = Follow::Mode::BEHIND;
	camera.follow->entity = 8;
	camera.follow->model = "models/big zombie.mdl";
	CHECK(saves->Write({ { {}, "s4" }, "Zombie", { camera } }));
	GoToMap("s4");
	CHECK(cvars["bxt_camera_follow_height"] == "5000");
	Command("bxt_camera_save", { "again" });
	CHECK(saves->Find({ {}, "s4" }, "again")->cameras[0].follow->model == "models/big zombie.mdl");
	RemoveCameras();
	GoToMap("c1a0");
	RemoveCameras();
}

// The tab for them, in the game.
static void TestSavesTab()
{
	const auto draw = [] { fake.drawn.clear(); fake.selected.clear(); DrawFrame(); };
	const auto key = [&](int key) {
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 1);
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 0);
		draw();
	};
	const auto drawn = [](const std::string& text) { return fake.drawn.find(text) != std::string::npos; };
	const auto type = [&](const std::string& text) {
		for (const char letter : text)
			key(letter);
	};
	demo_playing = 0;
	console_open = false;
	UseWholeMenu();
	GoToMap("t1");
	Command("bxt_camera_add", { "one" });
	Command("bxt_camera_add", { "two" });
	Command("bxt_camera_saves_menu");
	draw();
	CHECK(IsSelected("Saves"));
	key('s');
	type("first");
	key(K_ENTER);
	CHECK(drawn("first (now)") && drawn("The map t1") && drawn("2 cameras") && drawn("Load automatically") && drawn("today") && saves->Find({ {}, "t1" }, "first"));
	key('s');
	type("other");
	key(K_ENTER);
	CHECK(drawn("other (now)") && !drawn("first (now)") && UsedSave() == "other");
	// The first one again.
	GoToName(key, IsSelected, "        first", K_PGUP, K_PGDN);
	CHECK(drawn("No"));
	key('l');
	CHECK(drawn("first (now)") && drawn("Loaded \"first\"."));
	// A second click to save over another one, and to delete one.
	Command("bxt_camera_remove");
	GoToName(key, IsSelected, "        other", K_PGUP, K_PGDN);
	key(K_DEL);
	CHECK(drawn("Click again to delete \"other\".") && saves->Find({ {}, "t1" }, "other"));
	key(K_DEL);
	CHECK(!saves->Find({ {}, "t1" }, "other") && saves->Find({ {}, "t1" }, "first") && !drawn("        other"));
	key('r');
	key('x');
	key(K_ENTER);
	CHECK(saves->Find({ {}, "t1" }, "firstx") && UsedSave() == "firstx");
	Command("bxt_camera_saves_menu");
	RemoveCameras();
	GoToMap("c1a0");
	RemoveCameras();
}

// The lines for cameras, also from old files with mistakes.
static void TestCameraLines(const std::filesystem::path& file)
{
	std::ofstream(file) << "c1a0 old 1 2 3 4 5 60\n"
		"c1a0 some 1 2 3 4 5 60 height 99999 new 5 follow behind 8 \"models/big zombie.mdl\"\n"
		"c1a0 wrong 1 2 3 4 5 60 distance far smooth\nc1a0 bad 1 2 3 4 5 60 follow around\nc1a0 bad2 1 2 3 4 5 60 follow look -5 x\n";
	const auto read = SavedCameras(file).All();
	CHECK(read.size() == 5);
	if (read.size() == 5) {
		CHECK(read[0].settings.empty() && !read[0].follow);
		CHECK(read[1].settings.at("height") == 99999 && read[1].follow && read[1].follow->entity == 8
			&& read[1].follow->model == "models/big zombie.mdl" && read[1].follow->mode == Follow::Mode::BEHIND);
		CHECK(read[2].settings.empty() && !read[3].follow && !read[4].follow);
	}
	std::filesystem::remove(file);
	CHECK(!SavedCameras(file.parent_path() / "no such folder" / "cameras.txt").Save(read));
}

// The menu without the game, with many demos.
static void TestLists()
{
	struct Actions : MenuActions
	{
		std::vector<std::string> Cameras() override { return std::vector<std::string>(30, "camera"); }
		int selected = 0;
		int Selected() override { return selected; }
		void Select(int camera) override { selected = camera; }
		std::vector<Setting> Settings(MenuTab tab, MenuPage) override
		{
			std::vector<Setting> demos(tab == MenuTab::DEMOS ? 1000 : 0);
			for (size_t i = 0; i < demos.size(); ++i) {
				demos[i].name = "demo " + std::to_string(i);
				demos[i].slider = false;
				demos[i].path = "runs/" + demos[i].name;
			}
			return demos;
		}
		bool simple = false;
		bool Simple() override { return simple; }
		int played = -1;
		std::string Set(MenuTab, MenuPage, int setting, float) override { played = setting; return "Click again."; }
		std::string PlayFolder(int) override { return ""; }
		std::vector<DemoFile> AllDemos() override
		{
			std::vector<DemoFile> demos(1000);
			for (size_t i = 0; i < demos.size(); ++i)
				demos[i].name = "demo " + std::to_string(i);
			for (const auto name : { "runs/old/trick 3", "runs/trick 1", "Practice/trick 4", "runs/trick 2" }) {
				demos.emplace_back();
				demos.back().name = name;
			}
			for (auto& demo : demos)
				demo.map = "c1a0";
			return demos;
		}
		std::string demo;
		int ShowDemo(const std::string& name) override { demo = name; return name.rfind("demo ", 0) == 0 ? std::stoi(name.substr(5)) : -1; }
		std::set<int> locked;
		Lock LockOf(int camera) override { return camera == 2 ? Lock::IMPOSSIBLE : locked.count(camera) ? Lock::LOCKED : Lock::OPEN; }
		std::string ToggleLock(int camera) override { locked.insert(camera); return "Locked it."; }
		std::vector<std::string> saves, choices = { "The map: c1a0" };
		std::string saved_as;
		int clicked_save = -1;
		std::vector<std::string> SaveNames() override { return saves; }
		int SelectedSaveName() override { return clicked_save; }
		void ClickSave(int name) override { clicked_save = name; }
		void MoveSave(int direction) override { clicked_save += direction; }
		std::string NameOfSave() override { return clicked_save < 0 ? "" : saves[clicked_save].substr(saves[clicked_save].find_first_not_of(' ')); }
		std::vector<std::string> SaveChoices() override { return choices; }
		std::string SaveNew(int choice, const std::string& name) override { saved_as = std::to_string(choice) + ">" + name; return name == "taken" ? "It's there already." : ""; }
		std::string RenameSave(const std::string& name) override { saved_as = "renamed>" + name; return ""; }
		std::string default_name;
		std::string DefaultSaveName(int) override { return default_name; }
		std::set<MenuAction> disabled;
		bool Enabled(MenuAction action) override { return !disabled.count(action); }
		std::string Text(MenuAction) override { return ""; }
		MenuAction ran = MenuAction::NONE;
		std::string Run(MenuAction action) override { ran = action; return ""; }
		DemoOrder order;
		DemoOrder Order() override { return order; }
		void SetOrder(const DemoOrder& new_order) override { order = new_order; }
		Timeline timeline;
		Timeline DemoTimeline() override { return timeline; }
		double moved = -1;
		std::string MoveDemo(double position) override { moved = position; return ""; }
		std::vector<float> DemoSpeeds() override { return { 0.5f, 1, 2 }; }
		float DemoSpeed() override { return speed; }
		void SetDemoSpeed(float new_speed) override { speed = new_speed; }
		float speed = 1;
		std::string Rename(const std::string&) override { return ""; }
		size_t LongestName() override { return 32; }
		std::string SaveKind(const std::string&) override { return ""; }
		std::string RemoveKind(int) override { return ""; }
		bool KeysInGame() override { return false; }
		void SetKeysInGame(bool) override {}
		std::string keys = WHOLE_MENU_KEYS;
		std::string Keys() override { return keys; }
		void SetKeys(const std::string& new_keys) override { keys = new_keys; }
		double time = 100;
		double Time() override { return time; }
		int guide = -1;
		GuideFacts facts;
		int GuideStep() override { return guide; }
		void SetGuideStep(int step) override { guide = step; }
		GuideFacts ForGuide() override { return facts; }
		std::string open_keys[TAB_COUNT + 1] = { "f8", "", "f9", "", "" };
		std::string OpenKey(MenuTab tab) override { return open_keys[static_cast<int>(tab)]; }
		void SetOpenKey(MenuTab tab, const std::string& key) override { open_keys[static_cast<int>(tab)] = key; }
		std::vector<Ffmpeg> ffmpeg;
		std::string AnswerFfmpeg(Ffmpeg answer) override { ffmpeg.push_back(answer); return ""; }
		std::string Position() override { return "0 0"; }
		void SetPosition(const std::string&) override {}
		std::string buttons;
		std::string ButtonsPosition() override { return buttons; }
		void SetButtonsPosition(const std::string& position) override { buttons = position; }
		std::string controls, demos, button_order;
		std::string ControlsPosition() override { return controls; }
		void SetControlsPosition(const std::string& position) override { controls = position; }
		ButtonLayout layout = ButtonLayout::BLOCK;
		ButtonLayout Layout() override { return layout; }
		void SetLayout(ButtonLayout new_layout) override { layout = new_layout; }
		int columns[2] = { 4, 4 };
		int Columns(bool controls) override { return columns[controls]; }
		void SetColumns(bool controls, int count) override { columns[controls] = count; }
		std::string DemosPosition() override { return demos; }
		void SetDemosPosition(const std::string& position) override { demos = position; }
		std::string ButtonOrder() override { return button_order; }
		void SetButtonOrder(const std::string& new_order) override { button_order = new_order; }
		std::set<MenuAction> on;
		bool IsOn(MenuAction action) override { return on.count(action) != 0; }
		int read = 0;
		void ReadDemos() override { ++read; }
		std::string told;
		void Tell(const std::string& text) override { told = text; }
		float MenuTransparency() override { return 0; }
		float ButtonsTransparency() override { return 0; }
		std::vector<std::string> player_keys;
		std::vector<std::string> PlayerKeys() override { return player_keys; }
		MenuAction run = MenuAction::NONE;
		std::function<void()> opens;
		void RunInGame(MenuAction action) override
		{
			run = action;
			if (opens)
				opens();
		}
		bool asked = false;
		bool Asked() override { return std::exchange(asked, false); }
		std::string renamed, deleted;
		std::string RenameDemo(const std::string& path, const std::string& name) override { renamed = path + ">" + name; return ""; }
		std::string DeleteDemo(const std::string& path) override
		{
			asked = deleted != "ask " + path;
			deleted = asked ? "ask " + path : path;
			return asked ? "Click again to delete." : "Deleted.";
		}
		std::string sizes, own;
		std::string Sizes() override { return sizes; }
		void SetSizes(const std::string& new_sizes) override { sizes = new_sizes; }
		std::string OwnMenus() override { return own; }
		void SetOwnMenus(const std::string& menus) override { own = menus; }
		std::vector<std::string> presets;
		std::string loaded;
		std::vector<std::string> Presets() override { return presets; }
		std::string SavePreset(const std::string& name) override { presets.push_back(name); return ""; }
		std::string LoadPreset(const std::string& name) override { loaded = name; return ""; }
		std::string RemovePreset(const std::string&) override { presets.clear(); return ""; }
	} actions;
	struct : Canvas
	{
		std::string drawn, selected;
		void Fill(const Area&, const Color&) override {}
		std::map<std::string, Area> places;
		void Text(int x, int y, const std::string& text, const Color& color) override
		{
			if (color.g < 0.8f && color.b < 0.2f)
				selected += "|" + text + "|";
			drawn += text + "\n";
			places[text] = { x, y, TextWidth(text), 16 };
		}
		int TextWidth(const std::string& text) override { return static_cast<int>(text.size()) * 7; }
	} canvas;
	Menu menu(actions);
	menu.Open();
	const auto draw = [&] {
		canvas.drawn.clear();
		canvas.selected.clear();
		canvas.places.clear();
		menu.Draw(canvas, nullptr);
	};
	const auto shows = [&](int demo) { return canvas.drawn.find("demo " + std::to_string(demo) + "\n") != std::string::npos; };
	const auto point = [&](float x, float y) {
		menu.MoveMouse(-5000, -5000);
		menu.MoveMouse(x, y);
	};
	const auto key = [&](int key) {
		menu.KeyDown(key, false);
		menu.KeyUp(key);
		draw();
	};
	draw();
	// The menu is 624 x 458 at 0 0. The keys that open it also change the tab.
	key(K_F1 + 8);
	CHECK(menu.Tab() == MenuTab::DEMOS && shows(0));
	key(K_F1 + 7);
	CHECK(menu.Tab() == MenuTab::CAMERAS && !shows(0));
	point(90, 20);
	key(K_MOUSE1);
	CHECK(menu.Tab() == MenuTab::PATH && !shows(0));
	point(160, 20);
	key(K_MOUSE1);
	CHECK(menu.Tab() == MenuTab::DEMOS && shows(0) && shows(8) && !shows(9));

	// Dragging the bar, which is at the right side of the list. It doesn't select anything.
	point(614, 70);
	menu.KeyDown(K_MOUSE1, false);
	menu.MoveMouse(0, 120);
	draw();
	CHECK(!shows(0) && !shows(999));
	menu.MoveMouse(-300, 1000);
	draw();
	CHECK(shows(999) && actions.played == -1);
	menu.KeyUp(K_MOUSE1);
	menu.MoveMouse(0, -1000);
	draw();
	CHECK(shows(999));
	// A click next to the bar goes there, and the wheel scrolls.
	point(614, 66);
	key(K_MOUSE1);
	CHECK(shows(0));
	point(300, 200);
	key(K_MWHEELDOWN);
	CHECK(!shows(2) && shows(3) && shows(11) && !shows(12));
	key(K_MWHEELUP);
	key(K_MWHEELUP);
	CHECK(shows(0));
	// The keys go on from the selected one.
	key(K_PGDN);
	CHECK(shows(9) && !shows(0));
	key(K_ENTER);
	CHECK(actions.played == 9);
	point(100, 64 + 3 * 24 + 5);
	key(K_MOUSE1);
	CHECK(actions.played == 3 || shows(actions.played));

	// The headings sort the list, and the second click is for the other way around.
	key(K_PGDN);
	point(20, 50);
	key(K_MOUSE1);
	CHECK(actions.order.column == DemoOrder::NAME && !actions.order.reversed && shows(0) && actions.played != 0);
	key(K_MOUSE1);
	CHECK(actions.order.column == DemoOrder::NAME && actions.order.reversed);
	point(580, 50);
	key(K_MOUSE1);
	CHECK(actions.order.column == DemoOrder::DATE && !actions.order.reversed);

	// The timeline is below the symbols. The demo only moves when the mouse button is up.
	const auto drawn = [&](const char* text) { return canvas.drawn.find(text) != std::string::npos; };
	const float middle = 312, timeline_y = 336;
	point(middle, timeline_y);
	key(K_MOUSE1);
	CHECK(actions.moved == -1);
	actions.timeline = { 60, 600, { { 0, "c1a0" }, { 200, "c1a1" }, { 400, "c1a2" } } };
	draw();
	CHECK(drawn("1:00\n") && drawn("10:00\n") && drawn("  c1a1\n"));
	menu.KeyDown(K_MOUSE1, false);
	menu.MoveMouse(150, -100);
	draw();
	CHECK(actions.moved == -1 && drawn("  c1a2\n") && !drawn("1:00\n"));
	menu.MoveMouse(1000, 0);
	menu.KeyUp(K_MOUSE1);
	CHECK(actions.moved == 600);
	menu.KeyUp(K_MOUSE1);
	point(middle, timeline_y);
	actions.moved = -1;
	key(K_MOUSE1);
	CHECK(std::abs(actions.moved - 300) < 5);
	// Nothing happens if the page changes first.
	actions.moved = -1;
	menu.KeyDown(K_MOUSE1, false);
	key('o');
	CHECK(menu.Tab() == MenuTab::OPTIONS && drawn("Default settings"));
	menu.KeyUp(K_MOUSE1);
	CHECK(actions.moved == -1);
	key('o');
	CHECK(menu.Tab() == MenuTab::DEMOS);
	draw();
	menu.KeyDown(K_MOUSE1, false);
	actions.timeline = {};
	draw();
	menu.KeyUp(K_MOUSE1);
	CHECK(actions.moved == -1);

	// The list of cameras has a bar, too.
	key(K_TAB);
	key(K_TAB);
	key(K_TAB);
	point(184, 200);
	key(K_MOUSE1);
	CHECK(actions.selected == 0);
	key(K_PGDN);
	CHECK(actions.selected == 1);

	// Holding Esc removes a key, and a short press keeps it.
	const auto has = [&](const char* text) { return canvas.drawn.find(text) != std::string::npos; };
	menu.Close();
	menu.Open();
	key('o');
	key(K_PGDN);
	CHECK(has("Default settings") && !has("When keybinds work"));
	for (int i = 0; i < 10; ++i)
		key(K_PGDN);
	CHECK(has("Open the last tab") == false && has("- Keybinds\n    General\n") && has("    Saves\n") && has("Save over it"));
	const auto row = [&](const std::string& page, const std::string& name) {
		const auto selected = [&](const std::string& text) { return canvas.selected.find("|" + text + "|") != std::string::npos; };
		GoToName(key, selected, "    " + page, K_PGUP, K_PGDN);
		GoToName(key, selected, name);
	};
	row("Cameras", "New camera");
	key(K_ENTER);
	CHECK(has("Press a key") && has("Hold Esc"));
	key(K_ESCAPE);
	CHECK(menu.IsOpen() && actions.keys == WHOLE_MENU_KEYS && !has("Press a key"));
	key(K_ENTER);
	menu.KeyDown(K_ESCAPE, false);
	actions.time += 0.5;
	// The system repeats the key.
	menu.KeyDown(K_ESCAPE, false);
	draw();
	CHECK(has("Keep holding Esc") && actions.keys == WHOLE_MENU_KEYS);
	actions.time += 0.4;
	draw();
	menu.KeyUp(K_ESCAPE);
	CHECK(menu.IsOpen() && actions.keys == "add=NONE pointer=NONE scroll=ALT" && has("\"New camera\" has no keybind now.") && has("None"));
	key('n');
	CHECK(!has("Add this preset"));
	// Another button's key, which has none after that.
	key(K_ENTER);
	key('f');
	CHECK(actions.keys == "add=F fly=NONE pointer=NONE scroll=ALT" && has("\"Freecam\" has no keybind anymore."));
	// The same button on another tab has none either.
	key(K_TAB);
	key(K_TAB);
	CHECK(menu.Tab() == MenuTab::PATH && menu.GameAction('f', false) == MenuAction::ADD && menu.GameAction('n', false) == MenuAction::NONE);
	CHECK(menu.GameAction(K_INS, false) == MenuAction::PATH_ADD && menu.GameAction('g', false) == MenuAction::PATH_PLAY
		&& menu.GameAction('q', true) == MenuAction::PREVIOUS_DEMO && menu.GameAction(K_TAB, false) == MenuAction::NONE);
	// Taking the key of a button that's also on another tab. The one that has the old key there gets the new one.
	actions.keys = "play_folder=Y pointer=NONE scroll=ALT";
	key('o');
	row("Campath", "Play campath");
	key(K_ENTER);
	key('v');
	CHECK(actions.keys == "path_play=V play_folder=Y pointer=NONE record=G scroll=ALT" && !has("no key"));
	key(K_ENTER);
	key('g');
	CHECK(actions.keys == "play_folder=Y pointer=NONE scroll=ALT");
	actions.keys = WHOLE_MENU_KEYS;
	key(K_ENTER);
	key(K_SPACE);
	CHECK(actions.keys == "demo_pause=G path_play=SPACE play_folder=SPACE pointer=NONE scroll=ALT");
	actions.keys = WHOLE_MENU_KEYS;
	// A click on the page closes it and opens it again, and a page with only one part has no folder.
	const auto click_name = [&](const std::string& name) {
		const auto found = canvas.places.find(name);
		CHECK(found != canvas.places.end());
		if (found == canvas.places.end())
			return;
		point(found->second.x + 2.0f, found->second.y + 2.0f);
		key(K_MOUSE1);
	};
	click_name("- Keybinds");
	CHECK(has("+ Keybinds\n") && !has("    General\n") && has("Play campath"));
	click_name("+ Keybinds");
	CHECK(has("- Keybinds\n    General\n") && has("Play campath"));
	click_name("- Keybinds");
	click_name("Default settings");
	CHECK(!has("Play campath") && has("+ Keybinds\n"));
	click_name("+ Keybinds");
	CHECK(has("When keybinds work") && canvas.selected.find("|    General|") != std::string::npos);
	// The key that opens the tab.
	row("General", "Open the tab Campath");
	key(K_ENTER);
	key(K_F1 + 8);
	CHECK(has("F9 already opens the menu with the tab \"Demos\".") && actions.open_keys[1].empty());
	key(K_ENTER);
	key(K_F1 + 6);
	CHECK(actions.open_keys[1] == "F7" && has("Open the tab Campath"));
	key(K_ENTER);
	menu.KeyDown(K_ESCAPE, false);
	actions.time += 1;
	draw();
	menu.KeyUp(K_ESCAPE);
	CHECK(actions.open_keys[1].empty() && has("No keybind opens this now.") && menu.IsOpen());
	key(K_ESCAPE);
	CHECK(!menu.IsOpen());
	// It opens with the same page, and the button in the corner closes it.
	menu.Open();
	draw();
	CHECK(menu.Tab() == MenuTab::OPTIONS && has("When keybinds work"));
	point(605, 20);
	key(K_MOUSE1);
	CHECK(!menu.IsOpen());
	menu.Open();
	menu.ShowTab(MenuTab::CAMERAS);
	draw();
	actions.keys = WHOLE_MENU_KEYS;
	// Every tab has these.
	for (int i = 0; i < TAB_COUNT; ++i) {
		CHECK(has("Freecam") && has("Record video") && !has("Pause") && has("Hide picture") && has("Hide HUD"));
		CHECK(has("Lock camera") == (menu.Tab() == MenuTab::CAMERAS) && has("Previous camera") && has("Save as new") == (menu.Tab() == MenuTab::SAVES));
		key(K_TAB);
	}
	CHECK(menu.Tab() == MenuTab::CAMERAS && !has("Switch now"));
	CHECK(!has("Switching") && has("Demos\n"));

	// The buttons can leave the menu. They're at the bottom then, and the menu gets smaller and makes room for them.
	CHECK(!menu.Detached() && menu.Buttons().height == 0 && has("Buttons\n") && has("Controls\n"));
	menu.MoveMouse(-5000, -5000);
	menu.MoveMouse(canvas.places["Buttons"].x + 2.0f, canvas.places["Buttons"].y + 2.0f);
	key(K_MOUSE1);
	CHECK(menu.Detached() && actions.buttons == "0.500 1.000" && !has("Buttons\n") && !has("Controls\n") && has("To click them in the game, choose a \"Keybind to"));
	CHECK(menu.Buttons().x == 8 && menu.Buttons().y == 318 && menu.Buttons().height == 162);
	key(K_TAB);
	CHECK(menu.Tab() == MenuTab::PATH && has("New point") && !has("New camera"));
	// Its tabs change the one of the menu, and the options keep the buttons of the tab before them.
	point(30, 335);
	key(K_MOUSE1);
	CHECK(menu.Tab() == MenuTab::CAMERAS && has("New camera"));
	key('o');
	CHECK(menu.Tab() == MenuTab::OPTIONS && has("New camera") && has("Freecam"));
	key('n');
	CHECK(menu.Tab() == MenuTab::CAMERAS && has("Add this preset"));
	menu.Close();
	// Without the menu, only the buttons are there, and a click tells the game what to do.
	draw();
	CHECK(has("New camera") && has("Freecam") && !has("Search") && !has("Options") && !has("Add this preset"));
	menu.KeyDown(K_MOUSE1, false);
	CHECK(actions.run == MenuAction::NONE);
	menu.Point(true);
	point(30, 435);
	key(K_MOUSE1);
	CHECK(actions.run == MenuAction::FREECAM && !menu.IsOpen());
	// Dragging it, and it stays on the screen.
	point(300, 335);
	menu.KeyDown(K_MOUSE1, false);
	menu.MoveMouse(0, -159);
	draw();
	CHECK(menu.Buttons().y == 159 && actions.buttons == "0.500 1.000");
	menu.KeyUp(K_MOUSE1);
	CHECK(actions.buttons == "0.500 0.500");
	menu.KeyDown(K_MOUSE1, false);
	menu.MoveMouse(0, -1000);
	// Letting go of the pointer's key also ends it.
	menu.Point(false);
	draw();
	CHECK(menu.Buttons().y == 0 && actions.buttons == "0.500 0.000");
	menu.MoveMouse(0, 1000);
	draw();
	CHECK(menu.Buttons().y == 0);
	// Its keys work in the game, except for the ones that the player needs.
	CHECK(menu.DetachedAction(K_ENTER, false) == MenuAction::NONE && menu.DetachedAction('n', false) == MenuAction::ADD
		&& menu.DetachedAction('f', false) == MenuAction::FREECAM && menu.DetachedAction(K_SPACE, false) == MenuAction::NONE
		&& menu.DetachedAction(K_SPACE, true) == MenuAction::DEMO_PAUSE && menu.DetachedAction('b', true) == MenuAction::NONE);
	CHECK(has("\nN\n"));
	actions.player_keys = { "N" };
	draw();
	CHECK(!has("\nN\n") && has("New camera\n"));
	actions.player_keys.clear();
	// The keys for the pointer and for the buttons themselves.
	actions.keys = "detach=Y pointer=MOUSE3 scroll=ALT";
	CHECK(menu.IsPointerKey(K_MOUSE1 + 2) && !menu.IsPointerKey('n') && menu.DetachedAction('y', false) == MenuAction::DETACH);
	menu.Open();
	draw();
	key('y');
	CHECK(!menu.Detached() && actions.buttons.empty() && has("The buttons are in the menu again.") && has("Buttons\n"));
	// They go back to their last place.
	key('y');
	CHECK(actions.buttons == "0.500 0.000" && has("Hold MOUSE3 to use them."));
	key('y');
	menu.Close();
	draw();
	CHECK(canvas.drawn.empty());

	// The layouts. The controls for every tab can leave the menu without the other buttons.
	const auto find_text = [&](const std::string& text) {
		const auto found = canvas.places.find(text);
		return found == canvas.places.end() ? Area() : found->second;
	};
	const auto click = [&](const std::string& text) {
		draw();
		const auto at = find_text(text);
		CHECK(at.width > 0);
		point(at.x + 2.0f, at.y + 2.0f);
		key(K_MOUSE1);
	};
	// The pin at the top right of the first group.
	const auto click_pin = [&] {
		draw();
		const auto area = menu.Buttons();
		point(area.x + area.width - 20.0f, area.y + 20.0f);
		key(K_MOUSE1);
	};
	const auto drag = [&](const std::string& text, float dx, float x, float y) {
		draw();
		const auto at = find_text(text);
		CHECK(at.width > 0);
		point(at.x + dx, at.y + 2.0f);
		menu.KeyDown(K_MOUSE1, false);
		menu.MoveMouse(x, y);
		draw();
		menu.KeyUp(K_MOUSE1);
		draw();
	};
	// The first one, by its top.
	const auto drag_group = [&](float x, float y) {
		const auto area = menu.Buttons();
		point(area.x + area.width - 60.0f, area.y + 20.0f);
		menu.KeyDown(K_MOUSE1, false);
		menu.MoveMouse(x, y);
		draw();
		menu.KeyUp(K_MOUSE1);
		draw();
	};
	const auto on_screen = [&] {
		for (const auto& place : canvas.places)
			if (place.second.x < 0 || place.second.y < 0 || place.second.x + place.second.width > canvas.width || place.second.y + 16 > canvas.height)
				return false;
		return true;
	};
	canvas.width = 1920;
	canvas.height = 1080;
	actions.keys = "pointer=MOUSE3 scroll=ALT";
	actions.buttons.clear();
	menu.Open();
	menu.Point(true);
	menu.ShowTab(MenuTab::CAMERAS);
	click("Controls");
	CHECK(actions.layout == ButtonLayout::GROUPS && actions.controls == BESIDE && actions.buttons.empty() && menu.Detached() && !menu.TabDetached());
	CHECK(has("Buttons\n") && find_text("Controls").y < 40 && has("New camera") && has("Freecam"));
	CHECK(menu.DetachedAction('f', false) == MenuAction::FREECAM && menu.DetachedAction('n', false) == MenuAction::NONE);
	menu.Close();
	menu.Point(true);
	draw();
	CHECK(!has("New camera") && has("Freecam"));
	// A row, a column, two columns and a block again.
	const auto rows_and_columns = [&](const std::vector<std::string>& names) {
		std::set<int> x, y;
		for (const auto& name : names) {
			x.insert(find_text(name).x);
			y.insert(find_text(name).y);
		}
		return std::make_pair(static_cast<int>(y.size()), static_cast<int>(x.size()));
	};
	const std::vector<std::string> controls = { "Freecam", "Switch view", "Camera grid", "Previous camera", "Next camera", "Record video", "Hide picture", "Hide HUD" };
	for (const auto& shape : { std::make_pair(2, 4), std::make_pair(1, 8), std::make_pair(8, 1), std::make_pair(4, 2) }) {
		actions.columns[1] = shape.second;
		draw();
		CHECK(rows_and_columns(controls) == shape && on_screen());
	}
	actions.columns[1] = 4;
	// It snaps to the corner, and stays exactly there.
	draw();
	const auto fly_before = find_text("Freecam");
	const auto buttons_before = menu.Buttons();
	drag_group(static_cast<float>(1920 - 8 - buttons_before.x - buttons_before.width - 5), static_cast<float>(1080 - 8 - buttons_before.y - buttons_before.height + 6));
	CHECK(menu.Buttons().x + menu.Buttons().width == 1912 && menu.Buttons().y + menu.Buttons().height == 1072 && find_text("Freecam").x != fly_before.x);
	// The other group is next to it instead of below it.
	actions.buttons = "1 1";
	draw();
	const auto tab_group = menu.Buttons();
	CHECK(tab_group.y + tab_group.height == 1080 && find_text("Freecam").y + 16 < tab_group.y && on_screen());
	// It snaps to that group.
	drag("Campath", 100, -300, -400);
	const auto moved_group = menu.Buttons();
	CHECK(moved_group.x + moved_group.width < 1700 && actions.buttons != "1 1");
	click_pin();
	CHECK(actions.run == MenuAction::DETACH);

	// Every width fits on the screen, together with the small menu with the demos.
	for (const int width : { 640, 800, 1920 })
		for (const auto position : { "0 0", "0.5 0.5", "1 1" })
			for (const int columns : { 1, 2, 3, 4, 12 }) {
				canvas.width = width;
				canvas.height = width * 3 / 4;
				actions.buttons = actions.controls = actions.demos = position;
				actions.columns[0] = actions.columns[1] = columns;
				draw();
				CHECK(on_screen() && has("Demos\n") && has("New camera") && has("Freecam"));
			}
	canvas.width = 1920;
	canvas.height = 1080;
	menu.ResetPositions();
	CHECK(actions.buttons == "1 0" && actions.controls == BESIDE && actions.demos == "0.99 0.5" && actions.columns[0] == 1);

	// The small menu with the demos. It has its own list, and works while the menu is closed.
	actions.buttons = actions.controls = "";
	actions.timeline = { 60, 600, { { 0, "c1a0" }, { 200, "c1a1" }, { 400, "c1a2" } } };
	draw();
	const auto demo_menu = menu.Buttons();
	CHECK(demo_menu.width == 264 && demo_menu.x > 1600 && has("Demos\n") && shows(0) && shows(6) && !shows(7) && has("1:00\n") && has("10:00\n"));
	CHECK(!has("Freecam") && !has("Cameras") && menu.Detached() && !menu.TabDetached() && menu.DemosDetached());
	const auto over_small = [&](int x, int y) { point(static_cast<float>(demo_menu.x + x), static_cast<float>(demo_menu.y + y)); };
	over_small(60, 40 + 24 * 2 + 5);
	CHECK(menu.PointsAtDemos());
	key(K_MWHEELDOWN);
	CHECK(shows(3) && !shows(2));
	key(K_MWHEELUP);
	actions.played = -1;
	key(K_MOUSE1);
	CHECK(actions.played == 2 && actions.told == "Click again." && !menu.IsOpen());
	// The bar of the list, and the timeline.
	over_small(253, 44);
	menu.KeyDown(K_MOUSE1, false);
	menu.MoveMouse(0, 1000);
	draw();
	CHECK(shows(999) && !shows(0));
	menu.MoveMouse(0, -1000);
	draw();
	CHECK(shows(0));
	menu.KeyUp(K_MOUSE1);
	actions.moved = -1;
	const int below_list = 40 + 24 * 7 + 8;
	over_small(132, below_list + 12);
	key(K_MOUSE1);
	CHECK(std::abs(actions.moved - 300) < 10);
	// The symbols: previous, back, pause, forward and next, and below them the folder and recording.
	const int symbols = below_list + 28 + 16;
	const auto symbol = [&](int x, int y) {
		actions.ran = MenuAction::NONE;
		over_small(x, y);
		key(K_MOUSE1);
		return actions.ran;
	};
	CHECK(symbol(40, symbols) == MenuAction::PREVIOUS_DEMO && symbol(80, symbols) == MenuAction::DEMO_BACK && symbol(132, symbols) == MenuAction::DEMO_PAUSE
		&& symbol(180, symbols) == MenuAction::DEMO_FORWARD && symbol(220, symbols) == MenuAction::NEXT_DEMO);
	CHECK(symbol(30, symbols + 32) == MenuAction::DEMO_SLOWER && symbol(70, symbols + 32) == MenuAction::DEMO_SPEED && symbol(110, symbols + 32) == MenuAction::DEMO_FASTER);
	CHECK(symbol(148, symbols + 32) == MenuAction::PLAY_FOLDER && symbol(188, symbols + 32) == MenuAction::OPEN_FOLDER
		&& symbol(228, symbols + 32) == MenuAction::RECORD_DEMO);
	// The right mouse button on the ones for the speed has a list with all of them.
	for (const int x : { 30, 70, 110 }) {
		over_small(x, symbols + 32);
		key(K_MOUSE1 + 1);
		CHECK(has("Demo speed") && has("0.5x") && has("1x (normal)") && has("2x"));
		point(canvas.places["2x"].x + 5.0f, canvas.places["2x"].y + 5.0f);
		key(K_MOUSE1);
		CHECK(std::exchange(actions.speed, 1.0f) == 2 && !has("Demo speed"));
	}
	// Without a demo, the one in the middle plays the selected one.
	actions.disabled = { MenuAction::DEMO_PAUSE, MenuAction::DEMO_BACK };
	draw();
	actions.played = -1;
	CHECK(symbol(132, symbols) == MenuAction::NONE && actions.played == 2 && symbol(80, symbols) == MenuAction::NONE);
	actions.disabled.clear();
	// Its keys. Enter is only for it while the player holds the key for the pointer.
	CHECK(menu.DetachedAction('g', false) == MenuAction::PLAY_FOLDER && menu.DetachedAction('b', false) == MenuAction::RECORD_DEMO
		&& menu.DetachedAction(K_ENTER, false) == MenuAction::PLAY);
	const int read_before = actions.read;
	menu.Point(false);
	CHECK(menu.DetachedAction(K_ENTER, false) == MenuAction::NONE);
	menu.Point(true);
	CHECK(actions.read == read_before + 1);
	// What a button does, after the pointer was over it for a moment.
	over_small(40, symbols);
	draw();
	CHECK(!has("Plays the previous demo"));
	actions.time += 0.5;
	draw();
	CHECK(has("Previous\nQ\n") && has("Plays the previous demo"));
	over_small(60, 60);
	draw();
	CHECK(!has("Plays the previous demo"));
	// The open menu has its own list then, without the timeline and the symbols.
	menu.Open();
	menu.ShowTab(MenuTab::DEMOS);
	draw();
	CHECK(!has("Demo menu\n") && has("First map") && on_screen());
	menu.ShowTab(MenuTab::CAMERAS);
	key('b');
	CHECK(menu.Tab() == MenuTab::CAMERAS && actions.ran == MenuAction::RECORD_DEMO);
	click_pin();
	CHECK(actions.demos.empty() && !menu.DemosDetached());
	menu.ShowTab(MenuTab::DEMOS);
	draw();
	CHECK(has("1:00\n"));
	click("Demo menu");
	CHECK(menu.DemosDetached() && actions.demos == "0.990 0.500");
	menu.DetachDemos();
	menu.ShowTab(MenuTab::CAMERAS);

	// Another order for the buttons.
	const auto message = menu.EditOrder();
	draw();
	CHECK(message.rfind("Drag the buttons", 0) == 0 && has("Done\n") && !has("Buttons\n"));
	const auto second = find_text("Place last preset"), first = find_text("New camera"), third = find_text("Control camera");
	actions.ran = MenuAction::NONE;
	drag("New camera", 5, static_cast<float>(third.x - first.x), 0);
	CHECK(actions.button_order.rfind("cameras=place,control,add,remove,", 0) == 0 && find_text("New camera").x == third.x && find_text("Place last preset").x == first.x);
	drag("New camera", 5, static_cast<float>(second.x - third.x), 0);
	CHECK(find_text("New camera").x == second.x && find_text("Control camera").x == third.x && actions.ran == MenuAction::NONE);
	// The groups stay apart, and the keys do nothing now.
	const auto order_before = actions.button_order;
	const auto freecam = find_text("Freecam");
	drag("New camera", 5, static_cast<float>(freecam.x - second.x), static_cast<float>(freecam.y - second.y));
	CHECK(actions.button_order.find("fly") == std::string::npos);
	actions.button_order = order_before;
	key('n');
	CHECK(!has("Add this preset") && has("Done\n"));
	key(K_TAB);
	CHECK(menu.Tab() == MenuTab::PATH && has("Done\n") && has("New point"));
	drag("Hide HUD", 5, 0, static_cast<float>(find_text("Freecam").y - find_text("Hide HUD").y));
	CHECK(actions.button_order.find("controls=") != std::string::npos && actions.button_order.find("path=") == std::string::npos);
	key(K_ESCAPE);
	CHECK(menu.IsOpen() && !has("Done\n") && has("Buttons\n"));
	menu.EditOrder();
	click("Done");
	CHECK(!has("Done\n"));
	CHECK(ReadOrders(OrdersText(ReadOrders(actions.button_order))) == ReadOrders(actions.button_order) && ReadOrders("x path= cameras=a,b").at("cameras").size() == 2);
	menu.ShowTab(MenuTab::CAMERAS);
	draw();
	CHECK(find_text("Place last preset").x == first.x);
	// Buttons that the order doesn't have are at the end.
	actions.button_order = "cameras=lock,nothing";
	draw();
	CHECK(find_text("Lock camera").x == first.x && find_text("New camera").x == second.x);
	menu.ResetPositions();
	CHECK(actions.button_order.empty());
	menu.Close();
	menu.Point(true);
	// Only the controls were detached before, and all of them are after that.
	actions.layout = ButtonLayout::GROUPS;
	actions.buttons.clear();
	actions.controls = "0.2 0.3";
	menu.ChooseLayout(ButtonLayout::BLOCK);
	CHECK(menu.TabDetached() && actions.buttons == "0.200 0.300");
	// Detaching all of them when there are none, and the menu finds room.
	menu.ChooseLayout(ButtonLayout::GROUPS);
	actions.buttons = "0 0";
	actions.controls = "0.5 0.5";
	menu.Open();
	menu.Point(true);
	draw();
	CHECK(has("New camera") && has("Freecam") && on_screen());
	click_pin();
	CHECK(actions.buttons.empty());
	menu.Close();

	// It opens like it was the last time, also if the detached buttons have another tab now.
	menu.Open();
	menu.ShowTab(MenuTab::CAMERAS);
	draw();
	menu.Close();
	menu.ShowTab(MenuTab::DEMOS);
	menu.Open();
	menu.OpenLast();
	draw();
	CHECK(menu.Tab() == MenuTab::CAMERAS);
	menu.Close();
	menu.Point(false);
	canvas.width = 640;
	canvas.height = 480;
	actions.layout = ButtonLayout::BLOCK;
	actions.buttons.clear();
	actions.controls.clear();
	actions.demos.clear();
	actions.columns[0] = actions.columns[1] = 4;

	// The search. What fits to the open page comes first.
	actions.keys = WHOLE_MENU_KEYS;
	menu.Open();
	menu.ShowTab(MenuTab::CAMERAS);
	draw();
	const auto type = [&](const std::string& text) {
		for (const char letter : text)
			key(letter);
	};
	const auto before = [&](const char* first, const char* second) {
		const auto at = canvas.drawn.find(first);
		return at != std::string::npos && canvas.drawn.find(second, at) != std::string::npos;
	};
	key('i');
	CHECK(menu.Typing() && has("Type the name"));
	type("freeca");
	CHECK(has("freeca_\n") && has("Freecam\nEvery tab\nF\n") && before("Features\n", "Keybinds\n") && !has("Demos\n\n"));
	key(K_ENTER);
	CHECK(!menu.Typing() && menu.Tab() == MenuTab::CAMERAS && has("\"Freecam\" is marked now. Press F or click it"));
	// A button on another tab.
	key('i');
	type("new po");
	CHECK(has("New point\nCampath\nINS\n") && !has("New camera\nCameras"));
	key(K_BACKSPACE);
	key(K_ENTER);
	CHECK(menu.Tab() == MenuTab::PATH);
	// On the page with the keys, a key finds what it does.
	menu.ShowTab(MenuTab::OPTIONS);
	for (int i = 0; i < 10; ++i)
		key(K_PGDN);
	key('i');
	type("g");
	CHECK(before("Keybinds\n", "Play campath\nOptions, Keybinds, Campath\nG\n") && before("Play campath\n", "Features\n") == has("Features\n"));
	key(K_ENTER);
	CHECK(menu.Tab() == MenuTab::OPTIONS && has("When keybinds work") == false && has("Play campath\nG\n"));
	key(K_ENTER);
	CHECK(has("Press a key"));
	key(K_ESCAPE);
	// Demos are only there on their tab, and nothing starts.
	key('i');
	type("demo 777");
	CHECK(has("Nothing has this name."));
	key(K_ESCAPE);
	CHECK(menu.IsOpen() && !menu.Typing());
	menu.ShowTab(MenuTab::DEMOS);
	actions.played = -1;
	key('i');
	type("demo 77");
	CHECK(has("demo 77\nc1a0\n") && has("demo 770\n"));
	key(K_DOWNARROW);
	key(K_DOWNARROW);
	key(K_UPARROW);
	key(K_ENTER);
	CHECK(menu.Tab() == MenuTab::DEMOS && shows(770) && !shows(0) && actions.played == -1);
	// The mouse: the field to the right of the tabs, a result, and somewhere else.
	point(400, 20);
	key(K_MOUSE1);
	CHECK(menu.Typing());
	type("demo 9");
	const auto drawn_before = canvas.drawn;
	key(K_MWHEELDOWN);
	CHECK(canvas.drawn != drawn_before);
	key(K_MWHEELUP);
	point(100, 48 + 24 + 5);
	key(K_MOUSE1);
	CHECK(!menu.Typing() && shows(9) && actions.played == -1);
	// Demos in folders are below their folder, which can be closed. Enter goes to the first demo.
	key('i');
	type("trick");
	CHECK(before("Demos\n", "- Practice/\n1 demo\n") && before("- Practice/\n", "    trick 4\n") && before("    trick 4\n", "- runs/\n3 demos\n")
		&& before("- runs/\n", "    trick 1\n") && before("    trick 2\n", "    - old/\n1 demo\n") && before("    - old/\n", "        trick 3\n"));
	key(K_DOWNARROW);
	CHECK(has("Enter or a click opens or closes this folder"));
	key(K_ENTER);
	CHECK(has("+ runs/\n3 demos\n") && !has("trick 1\n") && !has("old/") && has("    trick 4\n"));
	key(K_LEFTARROW);
	CHECK(has("+ runs/\n"));
	key(K_RIGHTARROW);
	CHECK(has("- runs/\n") && has("trick 3\n"));
	// With the mouse, the first folder is in the second row.
	point(100, 48 + 24 + 5);
	key(K_MOUSE1);
	CHECK(menu.Typing() && has("+ Practice/\n") && !has("trick 4\n") && has("trick 1\n"));
	key(K_MOUSE1);
	CHECK(has("- Practice/\n"));
	key(K_ESCAPE);
	key('i');
	type("trick 3");
	CHECK(has("- runs/\n1 demo\n") && has("    - old/\n") && !has("Practice"));
	key(K_ENTER);
	CHECK(!menu.Typing() && actions.demo == "runs/old/trick 3" && actions.played == -1);
	key('i');
	type("x");
	point(30, 20);
	key(K_MOUSE1);
	CHECK(!menu.Typing() && menu.Tab() == MenuTab::CAMERAS);

	// The right mouse button opens a menu for a demo, and the choices are for that one.
	const auto click_on = [&](const std::string& text, int button = K_MOUSE1) {
		const auto found = canvas.places.find(text);
		CHECK(found != canvas.places.end());
		if (found == canvas.places.end())
			return;
		point(found->second.x + 2.0f, found->second.y + 5.0f);
		key(button);
	};
	const int RIGHT = K_MOUSE1 + 1;
	actions.timeline = {};
	menu.ShowTab(MenuTab::DEMOS);
	draw();
	for (int i = 0; i < 3; ++i)
		key(K_PGUP);
	click_on("demo 3", RIGHT);
	CHECK(has("Rename") && has("Delete") && has("Play from here") && menu.Busy() && actions.played == -1);
	// It asks first, and stays open for that.
	click_on("Delete");
	CHECK(actions.deleted == "ask runs/demo 3" && has("Click again\n") && has("Rename"));
	click_on("Click again");
	CHECK(actions.deleted == "runs/demo 3" && !has("Rename") && has("Deleted.") && !menu.Busy());
	click_on("demo 4", RIGHT);
	click_on("Rename");
	CHECK(menu.Typing() && has("demo 4_"));
	key(K_BACKSPACE);
	key('5');
	key(K_ENTER);
	CHECK(!menu.Typing() && actions.renamed == "runs/demo 4>demo 5" && actions.demo == "runs/demo 5");
	// A click somewhere else, or Esc, only closes it.
	for (const int other : { static_cast<int>(K_MOUSE1), static_cast<int>(K_ESCAPE) }) {
		actions.played = -1;
		click_on("demo 1", RIGHT);
		CHECK(has("Rename"));
		point(500, 5);
		key(other);
		CHECK(!has("Rename") && menu.IsOpen() && menu.Tab() == MenuTab::DEMOS && actions.played == -1);
	}
	click_on("demo 1", RIGHT);
	click_on("Play");
	CHECK(actions.played == 1 && !has("Rename"));
	// The lock next to a camera doesn't select it. The third one can't have one.
	actions.selected = 0;
	menu.ShowTab(MenuTab::CAMERAS);
	draw();
	const float lock_x = 170;
	key(K_DOWNARROW);
	key(K_UPARROW);
	point(lock_x, 48 + 24 + 5);
	draw();
	CHECK(has("A click locks this camera"));
	key(K_MOUSE1);
	CHECK(actions.locked.count(1) && actions.selected == 0 && has("Locked it."));
	key(K_UPARROW);
	point(lock_x, 48 + 24 * 2 + 5);
	key(K_MOUSE1);
	CHECK(actions.locked.size() == 1 && actions.selected == 2);

	// The tab for saves.
	menu.ShowTab(MenuTab::SAVES);
	draw();
	CHECK(has("There are no saves yet.") && has("Save as new") && !has("All settings"));
	actions.saves = { "- Maps", "    - c1a0", "        Long jump", "        Second" };
	draw();
	point(100, 48 + 24 * 3 + 5);
	key(K_MOUSE1);
	CHECK(actions.clicked_save == 3 && canvas.selected.find("Second") != std::string::npos);
	key(K_PGUP);
	CHECK(actions.clicked_save == 2);
	key('l');
	CHECK(actions.ran == MenuAction::LOAD_SAVE);
	key('r');
	CHECK(menu.Typing() && has("Long jump_"));
	key(K_BACKSPACE);
	key(K_ENTER);
	CHECK(!menu.Typing() && actions.saved_as == "renamed>Long jum");
	// With one place, only the name is missing.
	key('s');
	CHECK(menu.Typing());
	type("taken");
	key(K_ENTER);
	CHECK(menu.Typing() && has("It's there already."));
	for (int i = 0; i < 5; ++i)
		key(K_BACKSPACE);
	type("mine");
	key(K_ENTER);
	CHECK(!menu.Typing() && actions.saved_as == "0>mine");
	// Otherwise it asks, also from another tab.
	actions.choices = { "This demo: run_1", "The whole folder: runs", "The map: c1a0" };
	menu.ShowTab(MenuTab::CAMERAS);
	draw();
	key('s');
	CHECK(menu.Tab() == MenuTab::SAVES && has("What is it for?") && !menu.Typing());
	click_on("The whole folder: runs");
	type("whole");
	key(K_ENTER);
	CHECK(actions.saved_as == "1>whole");
	// With a key, and Esc.
	key('s');
	key('3');
	CHECK(menu.Typing());
	type("three");
	key(K_ENTER);
	CHECK(actions.saved_as == "2>three");
	// Typed with the player's keyboard layout. The keys themselves don't add anything then.
	menu.system_typing = true;
	actions.default_name = "easy_run_1";
	key('s');
	key('1');
	CHECK(menu.Typing() && has("easy_run_1_"));
	key('x');
	for (int i = 0; i < 10; ++i)
		key(K_BACKSPACE);
	for (const auto one : { " ", "M", "\xc3\xa4", "<", "/", ":", "\"", "\\", "|", "?", "*", ">", "\t", "!", "@", "\xe2\x82\xac" })
		menu.TypeText(one);
	draw();
	CHECK(has("M\xc3\xa4!@\xe2\x82\xac_"));
	key(K_BACKSPACE);
	CHECK(has("M\xc3\xa4!@_"));
	key(K_ENTER);
	CHECK(actions.saved_as == "0>M\xc3\xa4!@");
	// Not while nothing is typed.
	menu.TypeText("z");
	CHECK(!menu.Typing());
	menu.system_typing = false;
	actions.default_name.clear();
	CHECK(camera::Saves::ValidName("M\xc3\xa4ki") && !camera::Saves::ValidName("M\xc3") && !camera::Saves::ValidName("M\xa4"));
	key('s');
	key(K_ESCAPE);
	CHECK(menu.IsOpen() && !menu.Busy() && !menu.Typing());
	// The right mouse button, for a save and for a free place.
	point(100, 48 + 24 * 2 + 5);
	key(RIGHT);
	CHECK(actions.clicked_save == 2 && has("Save over it") && menu.Busy());
	key(K_ESCAPE);
	point(100, 48 + 24 * 5 + 5);
	key(RIGHT);
	CHECK(menu.Busy() && actions.clicked_save == 2);
	key(K_ESCAPE);
	// From the game, the menu only opens for that and closes again.
	menu.Close();
	actions.told.clear();
	menu.Open();
	menu.OpenFor(MenuAction::SAVE_NEW);
	draw();
	CHECK(menu.IsOpen() && has("What is it for?"));
	click_on("This demo: run_1");
	type("quick");
	key(K_ENTER);
	CHECK(actions.saved_as == "0>quick" && !menu.IsOpen() && actions.told.find("quick") != std::string::npos);
	menu.Open();
	menu.OpenFor(MenuAction::SAVE_NEW);
	key(K_ESCAPE);
	CHECK(!menu.IsOpen());
	menu.Open();
	menu.OpenFor(MenuAction::LOAD_SAVE);
	draw();
	CHECK(menu.IsOpen() && menu.Tab() == MenuTab::SAVES && !menu.Busy());

	// For one camera, which gets selected, and for the list.
	actions.selected = 0;
	menu.ShowTab(MenuTab::CAMERAS);
	draw();
	point(60, 48 + 24 * 2 + 5);
	key(RIGHT);
	CHECK(actions.selected == 2 && has("Rename") && has("Make default") && menu.RightClick());
	draw();
	click_on("Lock camera");
	CHECK(actions.ran == MenuAction::LOCK && !menu.Busy());
	menu.ShowTab(MenuTab::PATH);
	draw();
	point(60, 48 + 24 + 5);
	key(RIGHT);
	CHECK(actions.selected == 1 && has("Rename") && has("Remove campath"));
	key('h');
	CHECK(actions.ran == MenuAction::PICTURE && !has("Rename"));
	// There's nothing for it on the title.
	point(500, 5);
	CHECK(!menu.RightClick());

	// The corner at the bottom right changes the size, and the top left one stays.
	canvas.width = 1920;
	canvas.height = 1080;
	menu.ShowTab(MenuTab::DEMOS);
	draw();
	CHECK(shows(5) && !shows(14));
	const auto right_edge = [&] { return canvas.places["I"].x + 51; };
	point(right_edge() - 4.0f, canvas.places["Demo menu"].y + 17.0f);
	menu.KeyDown(K_MOUSE1, false);
	CHECK(menu.Busy());
	menu.MoveMouse(0, 24 * 5 + 3);
	draw();
	CHECK(actions.sizes == "menu=0.0x17");
	menu.KeyUp(K_MOUSE1);
	draw();
	const auto higher = actions.sizes;
	CHECK(!menu.Busy() && shows(14) && canvas.places["Cameras"].x == 16);
	const int first_edge = right_edge();
	point(first_edge - 4.0f, canvas.places["Demo menu"].y + 17.0f);
	menu.KeyDown(K_MOUSE1, false);
	menu.MoveMouse(110, 0);
	draw();
	CHECK(actions.sizes != higher && std::abs(right_edge() - first_edge - 110) <= 2);
	menu.KeyUp(K_MOUSE1);
	actions.sizes.clear();
	draw();

	// The player's own menus.
	menu.ShowTab(MenuTab::OPTIONS);
	draw();
	for (int i = 0; i < 100 && !canvas.places.count("New menu"); ++i)
		key(K_PGUP);
	CHECK(has("New menu\nMake one\n"));
	click_on("Make one");
	CHECK(menu.Typing() && has("Enter makes the menu"));
	type("my demos");
	key(K_ENTER);
	CHECK(actions.own.find("my_demos=1,") == 0 && menu.Detached() && has("Add a button\n") && has("my demos\n"));
	click_on("Choose from a list");
	CHECK(has("Add to \"my demos\"") && has("Demo: Pause") && has("Freecam") && !has("Key to use the mouse"));
	click_on("Demo: Pause");
	CHECK(actions.own.find(",1,demo_pause") != std::string::npos && has("Add to \"my demos\""));
	click_on("Place last preset");
	click_on("Save as new");
	key(K_ESCAPE);
	CHECK(menu.IsOpen() && actions.own.find(",1,demo_pause,place,save") != std::string::npos && !has("Add to"));
	// While the menu is closed, the buttons work, and their keys do too.
	const auto stands = [&] { return canvas.places.count("my demos") ? canvas.places["my demos"] : Area(); };
	menu.Close();
	menu.Point(true);
	draw();
	CHECK(has("my demos") && has("Place last preset") && menu.DetachedAction('p', false) == MenuAction::PLACE && menu.DetachedAction('n', false) == MenuAction::NONE);
	click_on("Place last preset");
	CHECK(actions.run == MenuAction::PLACE);
	// Wider, by the corner. Nothing else of the edges changes the size.
	const auto piece = menu.Buttons();
	point(static_cast<float>(piece.x + piece.width - 3), static_cast<float>(piece.y + piece.height - 3));
	menu.KeyDown(K_MOUSE1, false);
	menu.MoveMouse(static_cast<float>(piece.width), 0);
	draw();
	menu.KeyUp(K_MOUSE1);
	draw();
	CHECK(actions.own.find(",2,demo_pause,place,save") != std::string::npos && menu.Buttons().width > 1.8 * piece.width && menu.Buttons().x == piece.x && menu.Buttons().y == piece.y);
	// And higher, so the top stays.
	const auto low = menu.Buttons();
	point(static_cast<float>(low.x + low.width - 3), static_cast<float>(low.y + low.height - 3));
	menu.KeyDown(K_MOUSE1, false);
	menu.MoveMouse(0, 28);
	draw();
	menu.KeyUp(K_MOUSE1);
	draw();
	CHECK(actions.own.find(",1,demo_pause") != std::string::npos && menu.Buttons().y == low.y);
	// Dragging its top moves it.
	const auto at = stands();
	point(at.x + 2.0f, at.y + 2.0f);
	menu.KeyDown(K_MOUSE1, false);
	menu.MoveMouse(300, 200);
	draw();
	menu.KeyUp(K_MOUSE1);
	draw();
	CHECK(std::abs(stands().x - at.x - 300) < 10 && std::abs(stands().y - at.y - 200) < 10);
	click_on("Save as new", RIGHT);
	CHECK(has("Remove \"Save as new\"") && !has("Change the order"));
	click_on("Remove \"Save as new\"");
	CHECK(actions.own.find("save") == std::string::npos && !has("Save as new"));
	click_on("my demos", RIGHT);
	click_on("Hide this menu");
	CHECK(actions.own.find("my_demos=0,") == 0 && !menu.Detached() && !has("Place last preset"));
	menu.Point(false);

	// Its options, the order, and presets.
	menu.Open();
	draw();
	CHECK(has("On the screen\nHidden\n") && has("Demo: Pause\nRemove\n"));
	click_on("Hidden");
	CHECK(actions.own.find("my_demos=1,") == 0);
	// The right mouse button goes back.
	click_on("Shown", RIGHT);
	CHECK(actions.own.find("my_demos=0,") == 0);
	click_on("Hidden");
	menu.EditOrder();
	draw();
	point(canvas.places["Place last preset"].x + 2.0f, canvas.places["Place last preset"].y + 2.0f);
	menu.KeyDown(K_MOUSE1, false);
	menu.MoveMouse(0, -28);
	menu.KeyUp(K_MOUSE1);
	key(K_ESCAPE);
	CHECK(actions.own.find(",place,demo_pause") != std::string::npos);
	menu.ShowTab(MenuTab::OPTIONS);
	draw();
	key(K_PGDN);
	CHECK(has("What is pinned now\nSave as a preset\n"));
	click_on("Save as a preset");
	type("work");
	key(K_ENTER);
	CHECK(actions.presets.size() == 1 && has("work\nLoad\n"));
	click_on("Load");
	CHECK(actions.loaded == "work" && has("Loaded \"work\"."));
	click_on("Load", RIGHT);
	CHECK(has("Replace it"));
	click_on("Delete it");
	CHECK(has("Delete \"work\"?") && actions.presets.size() == 1);
	click_on("Delete it");
	CHECK(actions.presets.empty() && !menu.Busy());
	key(K_PGUP);
	click_on("Delete");
	click_on("Delete it");
	CHECK(actions.own.empty() && !has("On the screen") && !menu.Detached());

	// What the variables have.
	const auto menus = ReadOwnMenus("a_b=1,0.25,0.5,30,view,new_one nothing =1,2 c=0,x");
	CHECK(menus.size() == 1 && menus[0].name == "a b" && menus[0].columns == 12 && menus[0].buttons.size() == 2);
	CHECK(OwnMenusText(menus) == "a_b=1,0.2500,0.5000,12,view,new_one" && OwnMenusText({ { "empty" } }) == "empty=1,0.5000,0.3000,1");
	CHECK(ReadOwnMenus("empty=1,0.5000,0.3000,1").size() == 1);
	const auto sizes = ReadSizes("menu=26.5x12 demos=0x7 block=x y=-1x3");
	CHECK(sizes.size() == 2 && sizes.at("menu").rows == 12 && SizesText(sizes) == "demos=0.0x7 menu=26.5x12");
	const PinPresets file("menus for the tests.txt");
	CHECK(file.All().empty() && file.Save("one", { { "own", "a \"b\"" }, { "order", "" } }) && file.Save("two", {}) && file.Save("ONE", { { "own", "c" } }));
	CHECK(file.All().size() == 2 && file.All()[0].first == "one" && file.All()[0].second.at("own") == "c" && file.All()[0].second.size() == 1);
	CHECK(file.Remove("one") && file.All().size() == 1);
	std::filesystem::remove("menus for the tests.txt");

	// The guide asks once. The game's keys work while it's there, and it doesn't matter if other menus are pinned.
	menu.Close();
	menu.Point(false);
	actions.keys.clear();
	actions.buttons = actions.controls = actions.demos = "";
	actions.disabled = {};
	draw();
	CHECK(!menu.ShowsGuide() && !menu.Detached());
	actions.guide = 0;
	actions.facts.demo = true;
	draw();
	CHECK(!menu.ShowsGuide() && !has("Welcome"));
	actions.facts.demo = false;
	draw();
	CHECK(menu.Detached() && has("Welcome to the camera plugin") && has("No thanks"));
	menu.Point(true);
	click_on("No thanks");
	CHECK(actions.guide == -1 && !menu.ShowsGuide() && !has("Welcome") && actions.told.find("can start the guide again") != std::string::npos);
	actions.guide = 0;
	draw();
	click_on("Start the guide");
	CHECK(actions.guide == 1 && has("Your keybinds") && has("1 / 7") && has("Keep ALT") && !has("Back") && has("Skip guide"));
	const auto wait = [&] {
		actions.time += 6;
		draw();
		draw();
	};
	// It never goes on without the player.
	const auto next = [&] {
		const int step = actions.guide;
		wait();
		CHECK(actions.guide == step);
		click_on("Next");
		draw();
	};
	// A new key for the pointer is chosen in the options.
	menu.Open();
	menu.Point(true);
	draw();
	click_on("Choose another");
	CHECK(menu.Tab() == MenuTab::OPTIONS && menu.ChoosingKey() && has("Press a key"));
	key('y');
	CHECK(actions.keys == "pointer=Y" && !menu.ChoosingKey() && has("This is the whole menu, and F8"));
	menu.Close();
	actions.keys.clear();
	actions.guide = -1;
	draw();
	menu.StartGuide();
	draw();
	const std::string old_open_keys[2] = { std::exchange(actions.open_keys[0], ""), std::exchange(actions.open_keys[2], "") };
	click_on("Keep ALT");
	CHECK(has("Use F8") && !has("Keep ALT"));
	click_on("Use F8");
	CHECK(actions.open_keys[0] == "F8" && !has("Use F8") && has("opens the whole menu."));
	wait();
	CHECK(actions.guide == 1);
	menu.Open();
	draw();
	CHECK(actions.guide == 1 && has("This is the whole menu"));
	next();
	CHECK(actions.guide == 2 && has("Your first camera") && has("2 / 7") && has("Back"));
	actions.open_keys[0] = old_open_keys[0];
	actions.open_keys[2] = old_open_keys[1];
	// It goes on when there's a new camera, but not at once.
	menu.Close();
	draw();
	CHECK(has("Open the menu with"));
	actions.buttons = "1 0";
	menu.ShowTab(MenuTab::CAMERAS);
	draw();
	draw();
	CHECK(!has("Open the menu with"));
	wait();
	CHECK(actions.guide == 2);
	actions.facts.cameras = 1;
	draw();
	CHECK(actions.guide == 2 && has("Here is your new camera."));
	next();
	CHECK(actions.guide == 3 && has("Let it follow you"));
	actions.facts.follows = true;
	draw();
	next();
	CHECK(actions.guide == 4 && has("Fly around"));
	// Going back to something that is done doesn't go on by itself.
	click_on("Back");
	CHECK(actions.guide == 3 && has("This camera follows you."));
	wait();
	CHECK(actions.guide == 3);
	click_on("Next");
	// Flying and recording also have to stop.
	actions.facts.flies = true;
	draw();
	wait();
	CHECK(actions.guide == 4 && has("To stop:"));
	actions.facts.flies = false;
	draw();
	CHECK(has("Your own view is back."));
	next();
	CHECK(actions.guide == 5 && has("Record videos"));
	// The guide opens the pages that it's about, and closes the menu after that. It doesn't ask for a video.
	actions.opens = [&] { menu.Open(); };
	click_on("Back");
	click_on("Next");
	draw();
	CHECK(actions.guide == 5 && menu.IsOpen() && menu.Tab() == MenuTab::OPTIONS);
	next();
	CHECK(actions.guide == 6 && has("Watch your demos") && menu.Tab() == MenuTab::DEMOS);
	next();
	CHECK(!menu.IsOpen());
	actions.opens = nullptr;
	// The example is only there until the player says no.
	CHECK(actions.guide == 7 && has("A menu of your own") && ReadOwnMenus(actions.own).size() == 1 && !has("Next\n"));
	click_on("Back");
	CHECK(actions.guide == 6 && actions.own.empty());
	click_on("Next");
	CHECK(ReadOwnMenus(actions.own).size() == 1);
	click_on("No thanks");
	CHECK(actions.guide == 8 && actions.own.empty() && has("You're ready"));
	actions.guide = 7;
	draw();
	click_on("Skip guide");
	CHECK(actions.guide == -1 && actions.own.empty());
	actions.guide = 7;
	draw();
	click_on("Keep this one");
	CHECK(actions.guide == 8 && ReadOwnMenus(actions.own).size() == 1);
	click_on("Close");
	CHECK(actions.guide == -1 && ReadOwnMenus(actions.own).size() == 1);
	// If the player has one of their own, it stays.
	actions.own = "work=1,0.5,0.5,1,view";
	actions.guide = 7;
	draw();
	CHECK(has("You already have a menu") && ReadOwnMenus(actions.own).size() == 1);
	click_on("Skip guide");
	CHECK(actions.own == "work=1,0.5,0.5,1,view");
	actions.own.clear();
	actions.guide = 7;
	draw();
	click_on("Choose the buttons");
	CHECK(actions.guide == 8 && menu.Busy() && ReadOwnMenus(actions.own).size() == 1);
	key(K_ESCAPE);
	menu.EndGuide();
	menu.Close();
	menu.Point(false);
	actions.own.clear();
}

// A temporary camera, and what the player can do with it.
static void TestFreecam()
{
	auto& cvars = fake.cvars;
	RemoveCameras();
	const auto move = reinterpret_cast<decltype(&GameCreateMove)>(fake.hooks[reinterpret_cast<void*>(GameCreateMove)]);
	const auto fly = [&](float forward) {
		usercmd_t cmd{};
		keys = {};
		keys.forwardmove = forward;
		for (int i = 0; i < 5; ++i) {
			move(0.1f, &cmd, 1);
			DrawFrame();
		}
		keys = {};
		return cmd.forwardmove;
	};
	const auto wait = [] {
		for (int i = 0; i < 4; ++i) {
			std::this_thread::sleep_for(std::chrono::milliseconds(170));
			DrawFrame();
		}
	};
	const auto list = [] {
		fake.console.clear();
		Command("bxt_camera_list");
		return fake.console;
	};
	const auto x = [] { DrawFrame(); return drawn_origins.at(1); };
	const auto is_at = [](float a, float b) { return std::abs(a - b) < 0.1f; };

	// Without any camera. It starts at the player, who gets their view back.
	fake.console.clear();
	Command("bxt_camera_freecam");
	CHECK(Printed("You fly a temporary camera."));
	DrawFrame();
	CHECK(DrawFrame() == 3 && is_at(x(), 11) && seen_fov == 90);
	CHECK(fly(1000) == 0);
	const float flown = x();
	CHECK(std::abs(flown - 11) > 100);
	CHECK(list().find("There's no camera on this map") != std::string::npos);
	// Its zoom is its own.
	Command("bxt_camera_zoom_in");
	CHECK(cvars["bxt_camera_fov"] == "90");
	Command("bxt_camera_zoom_out");
	// Placing one leaves it there, and the freecam goes on.
	fake.console.clear();
	Command("bxt_camera_place");
	CHECK(Printed("Placed the camera \"1\"."));
	fly(1000);
	const float further = x();
	CHECK(std::abs(further - flown) > 100);
	Command("bxt_camera_place");
	CHECK(list().find("1. 1 at") != std::string::npos && Printed("2. 2 at") && !Printed("Freecam") && fake.console.find("(selected)") < fake.console.find("2. 2"));
	fake.console.clear();
	Command("bxt_camera_freecam");
	CHECK(Printed("You control the player again."));
	// It glides, and the player can already move.
	CHECK(std::abs(x() - further) < 50 && fly(1000) != 0);
	wait();
	DrawFrame();
	// Then the picture has the selected camera again.
	CHECK(is_at(x(), flown));
	fake.drawn.clear();
	DrawFrame();
	CHECK(fake.drawn.find("Freecam") == std::string::npos);

	// From the camera's view, and back to it.
	Command("bxt_camera_switch");
	DrawFrame();
	Command("bxt_camera_freecam");
	CHECK(is_at(x(), flown));
	fly(-1000);
	const float back = x();
	CHECK(std::abs(back - flown) > 100);
	Command("bxt_camera_freecam");
	CHECK(std::abs(x() - back) < 50);
	wait();
	CHECK(is_at(x(), flown));
	// Selecting another camera ends it.
	Command("bxt_camera_freecam");
	Command("bxt_camera_next");
	CHECK(is_at(x(), further) && fly(1000) != 0 && is_at(x(), further));
	// Controlling the selected one does that too, and moves that one.
	Command("bxt_camera_freecam");
	fake.console.clear();
	Command("bxt_camera_control");
	CHECK(Printed("You control the camera."));
	fly(1000);
	const float controlled = x();
	CHECK(std::abs(controlled - further) > 10);
	// Placing one doesn't take the control away.
	Command("bxt_camera_place");
	CHECK(list().find("3. 3 at") != std::string::npos && fake.console.find("(selected)") < fake.console.find("3. 3"));
	Command("bxt_camera_control");
	CHECK(is_at(x(), controlled));
	Command("bxt_camera_switch");
	// A point of a path is where the freecam is, and the camera stays.
	Command("bxt_camera_freecam");
	fly(1000);
	const float at = x();
	Command("bxt_camera_path_add");
	fake.console.clear();
	Command("bxt_camera_path");
	CHECK(Printed(("at " + std::to_string(static_cast<int>(std::lround(at))) + " ").c_str()));
	// A hidden camera doesn't matter, and stays hidden.
	Command("bxt_camera_freecam");
	wait();
	cvars["bxt_camera"] = "0";
	DrawFrame();
	CHECK(DrawFrame() == 1);
	Command("bxt_camera_freecam");
	DrawFrame();
	CHECK(DrawFrame() == 3);
	Command("bxt_camera_freecam");
	wait();
	DrawFrame();
	CHECK(DrawFrame() == 1);
	cvars["bxt_camera"] = "1";
	// Another map ends it, and it's never in the file.
	Command("bxt_camera_freecam");
	Command("bxt_camera_save_all");
	const auto saved = saves->All();
	CHECK(!saved.empty());
	for (const auto& save : saved)
		for (const auto& camera : save.cameras)
			CHECK(camera.name != "Freecam");
	Detour<void __cdecl()>("client:HUD_VidInit")();
	DrawFrame();
	CHECK(fly(1000) != 0 && is_at(x(), controlled));
	RemoveCameras();
	DrawFrame();
	CHECK(DrawFrame() == 1);
}

namespace camera
{
	extern const bxt_api* api;
	void BXT_CALL MenuMouseLost(bxt_plugin*, const char*, void*);
	void BXT_CALL MenuKey(bxt_plugin*, const char*, void*);
}

// A key like the plugin system gives it while a plugin has the shared pointer: the plugin gets BXT_EVENT_KEY first, and
// the mouse buttons, the wheel and Esc never come to the hooks of Key_Event().
static void SharedKey(int key, int down)
{
	static std::map<int, bool> kept, told;
	const bool mouse = (key >= K_MOUSE1 && key < K_MOUSE1 + 5) || key == K_MWHEELUP || key == K_MWHEELDOWN;
	const auto event = [&] {
		shared.down = down != 0;
		shared.kept = false;
		const auto name = key == K_ESCAPE ? "escape" : key == K_MWHEELUP ? "mwheelup" : key == K_MWHEELDOWN ? "mwheeldown"
			: mouse ? "mouse" + std::to_string(key - K_MOUSE1 + 1) : std::string(1, static_cast<char>(key));
		camera::MenuKey(nullptr, name.c_str(), nullptr);
	};
	if (!down) {
		if (std::exchange(told[key], false))
			event();
		if (std::exchange(kept[key], false))
			return;
	} else if (shared.shows) {
		told[key] = true;
		event();
		if (key == K_ESCAPE && !shared.kept) {
			shared.shows = false;
			camera::MenuMouseLost(nullptr, "", nullptr);
		}
		if ((kept[key] = shared.kept || mouse || key == K_ESCAPE))
			return;
	}
	Detour<void __cdecl(int, int)>("engine:Key_Event")(key, down);
}

static void TestSharedLook()
{
	const auto key = SharedKey;
	const auto shows = [](const char* text) { return shared.text.find(text) != std::string::npos; };
	const auto click = [&](const std::string& text) {
		const auto place = shared.places.at(text);
		shared.x = place.first + 2;
		shared.y = place.second + 2;
		DrawFrame();
		key(K_MOUSE1, 1);
		key(K_MOUSE1, 0);
		DrawFrame();
	};
	// For the tabs of the menu, which what's beside it can also have.
	const auto tab = [&](const std::string& text) {
		shared.places[text] = shared.first.at(text);
		click(text);
	};
	RemoveCameras();
	// Without the key for the pointer, the open menu always has the mouse.
	UseWholeMenu();
	auto& version = const_cast<bxt_api*>(camera::api)->version;
	version = 11;
	Command("bxt_camera_add");
	Command("bxt_camera_menu");
	DrawFrame();
	CHECK(shared.shows && shows("Studio\n") && shows("Cameras\n") && shows("New camera\n"));
	click("Options");
	// The shared look has its own pointer speed and transparency.
	click("    Look");
	CHECK(shows("Position\n") && !shows("Pointer speed") && !shows("Transparency"));
	// Another menu takes the pointer, and then this one closes.
	shared.shows = false;
	camera::MenuMouseLost(nullptr, "", nullptr);
	DrawFrame();
	CHECK(!shows("Studio\n") && !shared.shows);

	// With a key for the pointer, the open menu still has the pointer all the time, as the other plugins' menus do. The key
	// is then only for pinned things.
	fake.cvars["bxt_camera_menu_keys"] = "pointer=ALT";
	const int before = shared.shown;
	Command("bxt_camera_menu");
	DrawFrame();
	CHECK(shared.shown > before && shared.shows && shows("Studio\n"));
	key(K_ALT, 1);
	DrawFrame();
	CHECK(shared.shows);
	if (const auto file = std::getenv("BXT_MENU_DUMP"))
		std::ofstream(file) << shared.calls;
	key(K_ALT, 0);
	DrawFrame();
	CHECK(shared.shows);
	Command("bxt_camera_menu");
	DrawFrame();
	CHECK(!shows("Studio\n") && !shared.shows);

	// The player walks on while it's open. Clicks, the wheel and Esc are for the menu.
	Command("bxt_camera_menu");
	DrawFrame();
	for (const int walk : { 'w', 'd' }) {
		game_key = 0;
		const auto before_walking = shared.calls;
		key(walk, 1);
		CHECK(game_key == walk);
		key(walk, 0);
		DrawFrame();
		CHECK(shows("Studio\n") && shared.calls == before_walking);
	}
	game_key = 0;
	tab("Demos");
	CHECK(game_key == 0 && !shows("Field of view\n"));
	tab("Cameras");
	CHECK(game_key == 0 && shows("Field of view\n"));

	// The button menus are beside the open menu, with no buttons in it. They close with it, unless they're pinned. The
	// one for demos is hidden on their tab, which has the same.
	fake.cvars["bxt_camera_demos_position"] = "";
	fake.cvars["bxt_camera_buttons_layout"] = "1";
	DrawFrame();
	CHECK(shows("Pinned menus\n") && shows("Freecam\n") && shows("There are no demos yet.\n"));
	tab("Demos");
	CHECK(!shows("There are no demos yet.\n"));
	tab("Cameras");
	// A setting with more than two values has a list of them, and Actions has everything for the camera.
	CHECK(shows("+ New camera\n") && shows("Actions\n"));
	click("Nothing");
	CHECK(shows("You\n"));
	click("You");
	CHECK(shows("You\n") && !shows("Nothing\n"));
	click("You");
	click("Nothing");
	click("Actions");
	CHECK(shows("Rename\n") && shows("Make default\n"));
	key(K_ESCAPE, 1);
	key(K_ESCAPE, 0);
	DrawFrame();
	click("Pinned menus");
	CHECK(shows("Pinned stay on screen\n") && shows("Demo menu\n"));
	click("Controls");
	CHECK(!fake.cvars["bxt_camera_controls_position"].empty());
	Command("bxt_camera_menu");
	DrawFrame();
	CHECK(shows("Freecam\n") && !shows("Studio\n") && !shows("There are no demos yet.\n"));
	Command("bxt_camera_menu");
	DrawFrame();
	click("Pinned menus");
	click("Controls (pinned)");
	CHECK(fake.cvars["bxt_camera_controls_position"].empty());
	Command("bxt_camera_menu");
	DrawFrame();
	CHECK(!shows("Freecam\n") && !shows("Studio\n"));
	Command("bxt_camera_menu");
	DrawFrame();
	fake.cvars["bxt_camera_buttons_layout"] = "0";
	key(K_ESCAPE, 1);
	key(K_ESCAPE, 0);
	DrawFrame();
	CHECK(!shows("Studio\n") && !shared.shows);

	// The camera turns until the mouse button for that is let go, and meanwhile the pointer isn't there.
	Command("bxt_camera_menu");
	DrawFrame();
	key(K_MOUSE1 + 2, 1);
	DrawFrame();
	CHECK(!shared.shows);
	key(K_MOUSE1 + 2, 0);
	DrawFrame();
	CHECK(shared.shows && shows("Studio\n"));
	// Pinned buttons can be clicked while the player holds the key for the pointer.
	fake.cvars["bxt_camera_buttons_position"] = "0.3 0.3";
	Command("bxt_camera_menu");
	DrawFrame();
	CHECK(!shared.shows && !shows("Studio\n"));
	Detour<void __cdecl(int, int)>("engine:Key_Event")(K_ALT, 1);
	DrawFrame();
	CHECK(shared.shows);
	click("Hide picture");
	CHECK(shows("Show picture\n"));
	click("Show picture");
	CHECK(shows("Hide picture\n"));
	Detour<void __cdecl(int, int)>("engine:Key_Event")(K_ALT, 0);
	DrawFrame();
	CHECK(!shared.shows);
	fake.cvars["bxt_camera_buttons_position"] = "";
	DrawFrame();

	// With the bar for switching menus, the plugin system is told while the whole menu is open, and it stays below the bar.
	version = 12;
	shared.top = 100;
	fake.cvars["bxt_camera_menu_keys"] = "pointer=ALT";
	Command("bxt_camera_menu");
	DrawFrame();
	CHECK(shared.bar && shows("Studio\n") && shared.places.at("Studio").second >= 100);
	// Another menu opens.
	camera::MenuMouseLost(nullptr, "", nullptr);
	DrawFrame();
	CHECK(!shared.bar && !shows("Studio\n"));
	// Pinned things don't open the bar, and don't get the pointer while another menu has it.
	Command("bxt_camera_menu");
	DrawFrame();
	Command("bxt_camera_menu");
	DrawFrame();
	CHECK(!shared.bar);
	const int opens = shared.bar_opens;
	shared.refused = true;
	key(K_ALT, 1);
	DrawFrame();
	CHECK(!shared.shows && shared.bar_opens == opens);
	key(K_ALT, 0);
	DrawFrame();
	shared.refused = false;
	shared.top = 0;

	version = 3;
	shared.calls.clear();
	RemoveCameras();
	UseWholeMenu();
}

static void TestMenu()
{
	auto& cvars = fake.cvars;
	const auto key = [](int key, int down = 2) {
		if (down)
			Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 1);
		if (down != 1)
			Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 0);
	};
	const auto draw = [] {
		fake.drawn.clear(); fake.selected.clear();
		DrawFrame();
	};
	const auto drawn = [](const char* text) { return fake.drawn.find(text) != std::string::npos; };

	const auto move = reinterpret_cast<decltype(&GameCreateMove)>(fake.hooks[reinterpret_cast<void*>(GameCreateMove)]);

	RemoveCameras();
	cvars["bxt_camera_fov"] = "90";
	cvars["bxt_camera_position"] = "topleft";
	cvars["bxt_camera_size"] = "0.3";
	// The key that opens it also closes it, and the others don't get to the game.
	key('x');
	Command("bxt_camera_menu");
	draw();
	CHECK(drawn("No camera on this map yet."));
	key_saw_demo = -1;
	key('r');
	CHECK(key_saw_demo == -1);
	key('x');
	draw();
	CHECK(!drawn("Cameras") && key_saw_demo == -1);
	key('x');
	CHECK(key_saw_demo != -1);

	Command("bxt_camera_menu");
	Command("bxt_camera_add");
	Command("bxt_camera_add");
	draw();
	CHECK(IsSelected("Cameras") && IsSelected("2"));
	key('p');
	draw();
	CHECK(drawn("Added the camera \"Free camera\".") && !drawn("To put it here again") && IsSelected("Free camera"));
	key(K_DEL);
	key(K_PGUP);
	draw();
	CHECK(IsSelected("Cameras") && IsSelected("1"));

	// Settings with the keys.
	const auto draw_key = [&](int number) { key(number); draw(); };
	const auto select = [&](const std::string& name) { GoToName(draw_key, IsSelected, name); };
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_fov"] == "91");
	key(K_LEFTARROW);
	select("Follow");
	key(K_RIGHTARROW);
	draw();
	CHECK(drawn("The camera looks at the player."));
	key(K_DOWNARROW);
	key(K_RIGHTARROW);
	draw();
	CHECK(drawn("Follows behind"));
	fake.console.clear();
	Command("bxt_camera_list");
	CHECK(Printed("1. 1") && Printed("(selected), moves behind the player"));
	// It follows nothing until the player picks an entity. After that it goes back to the start.
	key(K_UPARROW);
	key(K_RIGHTARROW);
	draw();
	CHECK(drawn("It follows no entity yet.") && drawn("An entity, none picked yet"));
	key(K_RIGHTARROW);
	draw();
	CHECK(drawn("The camera moves behind your projectiles.") && drawn("Your projectiles") && drawn("Follow style"));
	key(K_RIGHTARROW);
	draw();
	CHECK(drawn("The camera doesn't follow anything now.") && drawn("Nothing"));
	// How it follows and how far away it is does nothing now.
	CHECK(!drawn("Follow style") && !drawn("Distance") && !drawn("Starting and stopping"));
	Command("bxt_camera_follow", { "player", "behind" });
	draw();
	CHECK(drawn("Follow style") && drawn("Distance"));
	key(K_DOWNARROW);
	key(K_DOWNARROW);
	key(K_DOWNARROW);
	key(K_DOWNARROW);
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_follow_distance"] == "155");
	key('m');
	CHECK(cvars["bxt_camera_default_distance"] == "155");
	key(K_PGDN);
	draw();
	CHECK(cvars["bxt_camera_follow_distance"] == "150");
	key('d');
	draw();
	CHECK(cvars["bxt_camera_follow_distance"] == "155");
	cvars["bxt_camera_default_distance"] = "150";

	// A new name.
	key('r');
	key(K_BACKSPACE);
	key('1');
	key(K_ENTER);
	draw();
	CHECK(drawn("There's already a camera with the name \"1\""));
	key(K_BACKSPACE);
	key(K_SHIFT, 1);
	key('x');
	key(K_SHIFT, 0);
	key(' ');
	key('n');
	key(K_ENTER);
	draw();
	CHECK(IsSelected("Cameras") && IsSelected("X n"));

	// The mouse moves the pointer and not the player. The settings are the ones in TestDemo().
	game_turns = false;
	usercmd_t cmd;
	static float turn[2];
	const auto point = [&](float x, float y) {
		// The same as the game does with the mouse.
		turn[0] = y * 0.02f * 3;
		turn[1] = -x * 0.022f * 3;
		game_turns_by = turn;
		move(0.01f, &cmd, 1);
		game_turns_by = nullptr;
	};
	fake.angles[0] = 7;
	fake.angles[1] = 8;
	keys = {};
	keys.forwardmove = 100;
	Command("bxt_camera_follow", { "player", "behind" });
	draw();
	// To the top left corner of the screen, and then to the slider of the distance, which is in the eighth row with the folders.
	point(-1000, -1000);
	CHECK(fake.angles[0] == 7 && fake.angles[1] == 8 && cmd.viewangles[1] == 8 && cmd.forwardmove == 100 && mouse_look.state == 4);
	// The picture is at the top left, so the menu is at the bottom right: 624 x 462, from 8 10.
	point(400, 50 + 7 * 24 + 12);
	key(K_MWHEELUP);
	CHECK(cvars["bxt_camera_follow_distance"] == "155");
	// The name is next to the slider: a click there is one step up, and a right click one step down.
	point(-160, 0);
	key(K_MOUSE1);
	key(K_MOUSE1);
	CHECK(cvars["bxt_camera_follow_distance"] == "165");
	key(K_MOUSE1 + 1);
	CHECK(cvars["bxt_camera_follow_distance"] == "160" && !drawn("Click again"));
	point(160, 0);
	key(K_MOUSE1, 1);
	const float middle = std::strtof(cvars["bxt_camera_follow_distance"].c_str(), nullptr);
	CHECK(middle > 50 && middle < 950);
	point(20, 200);
	CHECK(std::strtof(cvars["bxt_camera_follow_distance"].c_str(), nullptr) > middle + 50);
	point(1000, 0);
	CHECK(cvars["bxt_camera_follow_distance"] == "1000");
	key(K_MOUSE1, 0);
	point(-100, 0);
	CHECK(cvars["bxt_camera_follow_distance"] == "1000");
	// The first camera in the list.
	point(-1000, -1000);
	point(60, 70);
	key(K_MOUSE1);
	draw();
	CHECK(IsSelected("Cameras") && IsSelected("1"));
	// The last button.
	point(-1000, -1000);
	point(static_cast<float>(text_places.at("Hide HUD").first + 4), static_cast<float>(text_places.at("Hide HUD").second + 4));
	key(K_MOUSE1);
	CHECK(cvars["bxt_camera_hide_hud"] == "1");
	key(K_MOUSE1);
	CHECK(cvars["bxt_camera_hide_hud"] == "0");

	// The options.
	key('o');
	draw();
	CHECK(drawn("- Cameras") && IsSelected("    Picture") && drawn("+ Default settings") && drawn("+ Keybinds") && drawn("Camera view size") && !drawn("Flying speed"));
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera"] == "0");
	key(K_LEFTARROW);
	CHECK(cvars["bxt_camera"] == "1");
	key(K_DOWNARROW);
	key(K_DOWNARROW);
	key(K_LEFTARROW);
	CHECK(cvars["bxt_camera_position"] == "bottomright");
	cvars["bxt_camera_position"] = "topleft";

	// Other keys for the buttons.
	const auto row = [&](const std::string& page, const std::string& name) {
		GoToName(draw_key, IsSelected, "    " + page, K_PGUP, K_PGDN);
		GoToName(draw_key, IsSelected, name);
	};
	row("General", "When keybinds work");
	CHECK(drawn("Open the tab Cameras") && drawn("When you see their menu"));
	// Every default setting tells what it is for.
	row("Following", "Distance");
	CHECK(drawn("Only new cameras start with this."));
	row("View and control", "Flying speed");
	row("Cameras", "New camera");
	key(K_ENTER);
	draw();
	CHECK(drawn("Press a key"));
	key(K_ENTER);
	draw();
	CHECK(drawn("ENTER always does the same in the menu.") && drawn("Press a key"));
	// Two keys are swapped if the new one is already used.
	key('p');
	CHECK(cvars["bxt_camera_menu_keys"] == "add=P place=N pointer=NONE scroll=ALT");
	key(K_DOWNARROW);
	key(K_ENTER);
	key(K_F1);
	CHECK(cvars["bxt_camera_menu_keys"] == "add=P place=F1 pointer=NONE scroll=ALT");
	key(K_ENTER);
	key(K_ESCAPE);
	draw();
	CHECK(!drawn("Press a key") && cvars["bxt_camera_menu_keys"] == "add=P place=F1 pointer=NONE scroll=ALT");
	key('o');
	key(K_F1);
	draw();
	CHECK(drawn("Added the camera"));
	key('o');
	row("General", "Reset keybinds");
	key(K_ENTER);
	draw();
	CHECK(cvars["bxt_camera_menu_keys"].empty() && drawn("All buttons have their default keybinds again."));
	UseWholeMenu();
	// The key for the next tab works on all tabs, and can't be used by another button there.
	row("Every tab", "Next tab");
	key(K_ENTER);
	key('b');
	CHECK(cvars["bxt_camera_menu_keys"] == "pointer=NONE record_demo=TAB scroll=ALT tab=B");
	key('b');
	key('b');
	draw();
	CHECK(IsSelected("Campath"));
	key('b');
	draw();
	CHECK(IsSelected("Demos"));
	key('b');
	draw();
	CHECK(IsSelected("Saves"));
	key('b');
	key('b');
	cvars["bxt_camera_menu_keys"] = "pointer=NONE scroll=ALT";
	cvars["bxt_camera_menu_keys"] = "place=ESCAPE nothing add= what=G add=NOTHING pointer=NONE scroll=ALT";
	key('p');
	draw();
	CHECK(drawn("Added the camera"));
	// A button that the player didn't change has no key if they gave it to another one.
	cvars["bxt_camera_menu_keys"] = "place=J pointer=NONE scroll=ALT";
	draw();
	key('j');
	draw();
	CHECK(drawn("Added the camera"));
	cvars["bxt_camera_menu_keys"] = "pointer=NONE scroll=ALT";
	// The key that opens it.
	key('o');
	row("General", "Open the tab Cameras");
	CHECK(drawn("Open the tab Cameras") && drawn("None"));
	key(K_ENTER);
	key('s');
	draw();
	CHECK(drawn("S is already used in the menu."));
	key(K_ENTER);
	key(K_F1 + 8);
	// The plugin has it, without a bind of the game.
	CHECK(cvars["bxt_camera_open_keys"] == "cameras=F9" && fake.ran.find("bind \"F9\"") == std::string::npos);
	key('o');
	key(K_F1 + 8);
	draw();
	CHECK(!drawn("Cameras"));
	key(K_F1 + 8);
	draw();
	CHECK(drawn("Search") && IsSelected("Cameras"));
	key(K_F1 + 8);
	draw();
	CHECK(!drawn("Cameras"));
	// The key for the tab with the demos first shows that tab.
	const auto old_binding = fake.client.Key_LookupBinding;
	fake.client.Key_LookupBinding = [](const char* command) -> const char* {
		return command == std::string("bxt_camera_menu") ? "F9" : command == std::string("bxt_camera_demo_menu") ? "F10" : nullptr;
	};
	Command("bxt_camera_menu");
	draw();
	CHECK(drawn("Search") && IsSelected("Cameras"));
	key(K_F1 + 9);
	draw();
	CHECK(IsSelected("Demos"));
	key(K_F1 + 9);
	draw();
	CHECK(!drawn("Cameras"));
	Command("bxt_camera_demo_menu");
	draw();
	CHECK(IsSelected("Demos"));
	Command("bxt_camera_demo_menu");
	draw();
	CHECK(!drawn("Cameras"));
	// The first key always goes to the cameras, and closes the menu there.
	Command("bxt_camera_demo_menu");
	key(K_F1 + 8);
	draw();
	CHECK(drawn("Search") && IsSelected("Cameras"));
	key(K_F1 + 8);
	draw();
	CHECK(!drawn("Cameras"));
	Command("bxt_camera_menu");
	draw();
	CHECK(drawn("Search") && IsSelected("Cameras"));
	fake.client.Key_LookupBinding = old_binding;

	// Locked cameras stay there.
	RemoveCameras();
	Command("bxt_camera_set", { "1", "2", "3", "0", "50" });
	key('k');
	draw();
	CHECK(drawn("Locked the camera \"1\"."));
	fake.console.clear();
	Command("bxt_camera_control");
	key(K_DEL);
	Command("bxt_camera_follow", { "player", "behind" });
	Command("bxt_camera_set", { "9", "9", "9", "9", "9" });
	draw();
	CHECK(IsSelected("Cameras") && IsSelected("1") && !drawn("Controlling"));
	fake.console.clear();
	Command("bxt_camera_list");
	CHECK(Printed("1. 1 at 1 2 3") && Printed("(selected), locked"));
	// After looking at something, it looks where it did before.
	select("Follow");
	key(K_RIGHTARROW);
	draw();
	select("Follow style");
	key(K_RIGHTARROW);
	draw();
	CHECK(drawn("This camera is locked, so it can only look at something."));
	draw();
	draw();
	Command("bxt_camera_follow", { "off" });
	Command("bxt_camera_lock");
	fake.console.clear();
	Command("bxt_camera_control");
	Command("bxt_camera_control");
	CHECK(Printed("bxt_camera_set 1.00 2.00 3.00 0.00 50.00"));
	Command("bxt_camera_follow", { "player", "behind" });
	fake.console.clear();
	Command("bxt_camera_lock");
	CHECK(Printed("can't be locked"));
	Command("bxt_camera_follow", { "off" });

	// Flying closes it. Opening it again stops the player and the camera, and closing it goes on with flying.
	key('f');
	draw();
	CHECK(!drawn("Cameras") && drawn("Freecam"));
	Command("bxt_camera_menu");
	draw();
	fake.console.clear();
	point(10, 0);
	CHECK(cmd.forwardmove == 0);
	key(K_ESCAPE);
	draw();
	CHECK(!drawn("Cameras") && drawn("Freecam"));
	Command("bxt_camera_freecam");
	// The view goes back to the player's own one.
	for (int i = 0; i < 4; ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
		DrawFrame();
	}

	// The console is more important, and without a HUD the game has the keys.
	console_open = true;
	fake.console.clear();
	Command("bxt_camera_menu");
	CHECK(Printed("Close the console to use the menu."));
	key_saw_demo = -1;
	key('n');
	CHECK(key_saw_demo != -1);
	console_open = false;
	for (int i = 0; i < 40; ++i)
		DrawFrame(false);
	key_saw_demo = -1;
	key('n');
	CHECK(key_saw_demo != -1);
	// The key for the console closes it.
	Command("bxt_camera_menu");
	key('`');
	CHECK(console_open);
	key('`');
	draw();
	CHECK(!console_open && !drawn("Cameras"));

	// Moving the menu by its title. It stays there.
	Command("bxt_camera_menu");
	draw();
	point(-1000, -1000);
	point(500, 45);
	key(K_MOUSE1, 1);
	point(-10, -6);
	key(K_MOUSE1, 0);
	point(100, 100);
	draw();
	CHECK(cvars["bxt_camera_menu_position"] == "0.000 0.222");
	key(K_ESCAPE);
	Command("bxt_camera_menu");
	draw();
	point(-1000, -1000);
	point(100, 5);
	key(K_MOUSE1);
	CHECK(cvars["bxt_camera_menu_position"] == "0.000 0.222");
	key('o');
	row("Look", "Position");
	CHECK(drawn("Pointer speed") && drawn("Yours"));
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_menu_position"].empty());
	key('o');
	key(K_ESCAPE);

	// The list of demos.
	const std::filesystem::path demos = "demos for the tests";
	std::filesystem::remove_all(demos);
	std::filesystem::create_directory(demos);
	const auto write = [&](const char* name, const char* map, std::vector<float> parts, int age) {
		std::vector<char> data(544);
		std::memcpy(data.data(), "HLDEMO", 6);
		std::strcpy(&data[16], map);
		const auto number = [&](size_t at, auto value) { std::memcpy(&data[at], &value, sizeof(value)); };
		if (!parts.empty()) {
			number(540, 544);
			data.resize(548 + 92 * parts.size());
			number(544, static_cast<int>(parts.size()));
			for (size_t i = 0; i < parts.size(); ++i)
				number(548 + 92 * i + 76, parts[i]);
		}
		std::ofstream(demos / name, std::ios::binary).write(data.data(), static_cast<std::streamsize>(data.size()));
		std::filesystem::last_write_time(demos / name, std::filesystem::file_time_type::clock::now() - std::chrono::hours(age));
	};
	write("old run.dem", "c1a0", { 0, 60, 25 }, 3);
	write("new.DEM", "c1a4b", {}, 1);
	write("bad;name.dem", "c1a4b", {}, 0);
	std::ofstream(demos / "broken.dem") << "nothing";
	std::filesystem::last_write_time(demos / "broken.dem", std::filesystem::file_time_type::clock::now() - std::chrono::hours(9));
	std::ofstream(demos / "notes.txt") << "nothing";
	std::filesystem::create_directories(demos / "runs/easy");
	std::filesystem::create_directories(demos / "empty");
	write("runs/run_1.dem", "c0a0", { 5 }, 20);
	write("runs/run_2.dem", "c0a0", { 5 }, 19);
	write("runs/easy/run_3.dem", "c0a0", { 5 }, 21);
	const auto found = FindDemos(demos);
	CHECK(found.size() == 6 && found[0].name == "new" && found[0].map == "c1a4b" && found[0].seconds == 0);
	CHECK(found.size() == 6 && found[1].name == "old run" && found[1].seconds == 85 && found[2].name == "broken" && found[2].map.empty());
	CHECK(FindDemos("no such folder").empty());
	// Noon of 26 December 2026, wherever the test runs.
	std::tm noon{};
	noon.tm_year = 126;
	noon.tm_mon = 11;
	noon.tm_mday = 26;
	noon.tm_hour = 12;
	const auto today = std::mktime(&noon);
	constexpr int HOUR = 3600;
	CHECK(DayText(today - 11 * HOUR, today) == "today" && DayText(today - 13 * HOUR, today) == "yesterday");
	CHECK(DayText(today - 48 * HOUR, today) == "24 Dec" && DayText(today - 365 * 24 * HOUR, today) == "Dec 2025");
	CHECK(found.size() == 6 && std::abs(std::difftime(std::time(nullptr), found[0].Time()) - HOUR) < 60);
	CHECK(found.size() == 6 && found[3].name == "runs/run_2" && found[4].name == "runs/run_1" && found[5].name == "runs/easy/run_3");
	const auto tree = [&](const std::set<std::string>& open) {
		std::string text;
		for (const auto& row : DemoTree(found, open))
			text += std::string(row.depth, ' ') + row.name + (row.file ? "" : "/" + std::to_string(row.count)) + "\n";
		return text;
	};
	CHECK(tree({}) == "runs/3\nnew\nold run\nbroken\n");
	const auto sorted = [](const char* order) {
		std::vector<DemoFile> demos(5);
		const char* const names[] = { "run_10", "Run_2", "a", "run_2b", "run_02" };
		const char* const maps[] = { "c1a0", "c1a0", "", "c2a1", "c1a0d" };
		for (int i = 0; i < 5; ++i) {
			demos[i].name = names[i];
			demos[i].map = maps[i];
			demos[i].seconds = i % 3;
			demos[i].time += std::chrono::seconds(i * i % 7);
		}
		SortDemos(demos, ReadOrder(order));
		std::string text;
		for (const auto& demo : demos)
			text += demo.name + " ";
		return text;
	};
	CHECK(sorted("name") == "a Run_2 run_02 run_2b run_10 " || sorted("name") == "a run_02 Run_2 run_2b run_10 ");
	CHECK(sorted("-name") == "run_10 run_2b run_02 Run_2 a " || sorted("-name") == "run_10 run_2b Run_2 run_02 a ");
	CHECK(sorted("map") == "a Run_2 run_10 run_02 run_2b " && sorted("LENGTH") == "a Run_2 run_02 run_2b run_10 ");
	CHECK(sorted("-length") == "run_2b run_10 Run_2 run_02 a " && sorted("date") == "a run_02 run_2b Run_2 run_10 ");
	CHECK(sorted("-date") == "run_10 Run_2 run_02 run_2b a " && sorted("what") == sorted("date") && sorted("") == sorted("date"));
	CHECK(OrderText(ReadOrder("-map")) == "-map" && OrderText(ReadOrder("-")) == "date");
	CHECK(tree({ "runs" }) == "runs/3\n easy/1\n run_2\n run_1\nnew\nold run\nbroken\n");
	CHECK(tree({ "runs", "runs/easy" }) == "runs/3\n easy/1\n  run_3\n run_2\n run_1\nnew\nold run\nbroken\n");
	CHECK(tree({ "runs/easy" }) == tree({}));

	// The files are read again when the page was closed for some time.
	std::this_thread::sleep_for(std::chrono::milliseconds(600));
	cvars["bxt_camera_demo_everything"] = "0";
	Command("bxt_camera_demo_menu");
	draw();
	CHECK(IsSelected("Demos") && drawn("+ runs/") && drawn("3 demos") && !drawn("run_1") && drawn("old run") && drawn("c1a0") && drawn("1:25"));
	std::filesystem::remove_all(demos);
	fake.ran.clear();
	key(K_ENTER);
	draw();
	CHECK(drawn("- runs/") && drawn("    + easy/") && drawn("    run_1"));
	key(K_DOWNARROW);
	key(K_DOWNARROW);
	key(K_ENTER);
	key(K_ENTER);
	CHECK(fake.ran == "playdemo \"runs/run_2\"");
	fake.ran.clear();
	key(K_UPARROW);
	key(K_UPARROW);
	key(K_ENTER);
	draw();
	CHECK(drawn("+ runs/") && !drawn("run_1"));
	key(K_DOWNARROW);
	key(K_DOWNARROW);
	key(K_ENTER);
	draw();
	CHECK(fake.ran.empty() && drawn("Click again to play \"old run\". This ends the game"));
	key(K_ENTER);
	CHECK(fake.ran == "playdemo \"old run\"");
	Detour<void __cdecl(const char*)>("engine:Cbuf_AddText")("playdemo \"old run\"\n");
	// Left and right only open and close folders.
	fake.ran.clear();
	key(K_RIGHTARROW);
	key(K_LEFTARROW);
	CHECK(fake.ran.empty());
	key(K_UPARROW);
	key(K_UPARROW);
	key(K_LEFTARROW);
	draw();
	CHECK(drawn("+ runs/"));
	key(K_RIGHTARROW);
	key(K_RIGHTARROW);
	draw();
	CHECK(drawn("- runs/"));
	key(K_LEFTARROW);
	// The page stays the same while another tab is open.
	key(K_DOWNARROW);
	key(K_DOWNARROW);
	for (int i = 0; i < TAB_COUNT; ++i)
		key(K_TAB);
	fake.ran.clear();
	key(K_ENTER);
	key(K_ENTER);
	CHECK(fake.ran == "playdemo \"old run\"");
	// A whole folder, and from a demo on.
	fake.ran.clear();
	draw();
	key('g');
	draw();
	CHECK(fake.ran.empty() && drawn("Click again to play 2 demos from \"old run\" on. This ends"));
	key('g');
	draw();
	CHECK(fake.ran == "playdemo \"old run\"" && drawn("Playing 2 demos."));
	key('e');
	CHECK(fake.ran == "playdemo \"broken\"");
	key('q');
	CHECK(fake.ran == "playdemo \"old run\"");
	// One click too many doesn't stop it, and holding the key neither.
	key('g', 1);
	key('g', 1);
	key('g');
	draw();
	CHECK(drawn("Click again to stop the folder"));
	key('g');
	draw();
	CHECK(drawn("The folder stops after this demo."));
	key(K_UPARROW);
	key(K_UPARROW);
	key('g');
	draw();
	CHECK(drawn("Click again to play the 3 demos in \"runs\"."));
	key('g');
	draw();
	CHECK(fake.ran == "playdemo \"runs/easy/run_3\"" && drawn("1 of 3"));
	key('g');
	key('g');
	key(K_DOWNARROW);
	key(K_DOWNARROW);
	Detour<void __cdecl(const char*)>("engine:Cbuf_AddText")("playdemo \"old run\"\n");
	key('u');
	draw();
	CHECK(cvars["bxt_camera_hide_hud"] == "1" && drawn("Show HUD") && drawn("The HUD is hidden."));
	key('u');
	// The buttons for demos, and the menu stays open when a demo loads a level.
	key(K_SPACE);
	demo_playing = 1;
	Detour<void __cdecl()>("client:HUD_VidInit")();
	for (int i = 0; i < 40; ++i)
		DrawFrame(false);
	draw();
	CHECK(drawn("Playing") && drawn("1:25"));
	fake.ran.clear();
	fake.console.clear();
	key('b');
	Command("bxt_camera_demo_record");
	CHECK(fake.ran.empty() && Printed("A demo is playing now."));
	key(K_ESCAPE);
	demo_playing = 0;

	// The timeline of a demo that plays.
	std::filesystem::create_directory(demos);
	WriteDemo(demos / "long.dem", true);
	Detour<void __cdecl(const char*)>("engine:Cbuf_AddText")("playdemo long\n");
	fake.level = "maps/tl_b.bsp";
	demo_start = 1;
	StartDemo();
	for (int i = 0; i < 150; ++i)
		DemoFrame();
	Command("bxt_camera_demo_menu");
	draw();
	CHECK(drawn("0:11") && drawn("0:30"));
	key(K_ESCAPE);
	fake.level = "maps/c1a0.bsp";
	demo_start = 100;
	demo_playing = 0;
	DemoFrame();
	Command("bxt_camera_demo_menu");
	draw();
	CHECK(!drawn("0:30"));
	key(K_ESCAPE);
	std::filesystem::remove_all(demos);

	// A demo that the menu starts. The commands of plugins don't go through the function that has the name.
	std::filesystem::create_directory(demos);
	WriteDemo(demos / "other.dem", true);
	std::this_thread::sleep_for(std::chrono::milliseconds(600));
	Command("bxt_camera_demo_menu");
	key(K_PGUP);
	key(K_ENTER);
	key(K_ENTER);
	CHECK(fake.ran == "playdemo \"other\"");
	const auto level = [&](bool second) {
		fake.level = second ? "maps/tl_b.bsp" : "maps/tl_a.bsp";
		demo_start = second ? 1 : 100;
		StartDemo();
	};
	level(false);
	for (int i = 0; i < 150; ++i)
		DemoFrame();
	draw();
	CHECK(drawn("0:01") && drawn("0:30") && drawn("Playing"));
	// It stops before the end while the menu is open, and starts again after that.
	level(true);
	for (int i = 0; i < 2100; ++i)
		DemoFrame();
	draw();
	CHECK(client_time > 20.75 && client_time < 20.95 && drawn("0:29") && drawn("This is the end of the demo"));
	fake.ran.clear();
	key(K_SPACE);
	CHECK(fake.ran == "playdemo \"other\"");
	level(false);
	for (int i = 0; i < 100; ++i)
		DemoFrame();
	draw();
	CHECK(client_time > 100.5 && client_time < 101.1 && !drawn("This is the end"));
	// The small menu with the demos does the same while it's on the screen.
	key(K_ESCAPE);
	cvars["bxt_camera_demos_position"] = "0.99 0.5";
	const auto runs_to_end = [&] {
		level(true);
		for (int i = 0; i < 2100; ++i)
			DemoFrame();
		return client_time > 21.9;
	};
	CHECK(!runs_to_end() && client_time > 20.75 && client_time < 20.95);
	fake.ran.clear();
	Command("bxt_camera_demo_pause");
	CHECK(fake.ran == "playdemo \"other\"");
	level(false);
	cvars["bxt_camera_hide_hud"] = "1";
	CHECK(runs_to_end());
	cvars["bxt_camera_hide_hud"] = "0";
	cvars["bxt_camera_demos_position"] = "";
	// Without a menu, it goes on to the end.
	level(true);
	for (int i = 0; i < 2100; ++i)
		DemoFrame();
	CHECK(client_time > 21.9);
	fake.level = "maps/c1a0.bsp";
	demo_start = 100;
	demo_playing = 0;
	DemoFrame();
	std::filesystem::remove_all(demos);

	// Sorting.
	Command("bxt_camera_options_menu");
	key(K_PGUP);
	draw();
	CHECK(drawn("Sort demos") && drawn("Newest first"));
	key(K_UPARROW);
	key(K_RIGHTARROW);
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_demo_sort"] == "name");
	key(K_LEFTARROW);
	CHECK(cvars["bxt_camera_demo_sort"] == "-date");
	key(K_RIGHTARROW);
	key(K_LEFTARROW);
	key(K_LEFTARROW);
	CHECK(cvars["bxt_camera_demo_sort"] == "date");
	Command("bxt_camera_options_menu");
	// Recording demos, which have their own folder.
	Command("bxt_camera_demo_menu");
	key('b');
	CHECK(fake.ran.find("bxt_autorecord \"demos/") == 0 && std::filesystem::is_directory(demos / "demos"));
	fake.recording_demo = true;
	draw();
	CHECK(drawn("Recording the demo demos/"));
	key('b');
	CHECK(fake.ran == "stop");
	fake.recording_demo = false;
	Command("bxt_camera_demo_record", { "my", "run" });
	CHECK(fake.ran == "bxt_autorecord \"demos/my run\"");
	write("demos/my run.dem", "c1a0", { 5 }, 0);
	fake.ran.clear();
	fake.console.clear();
	Command("bxt_camera_demo_record", { "my run" });
	CHECK(fake.ran.empty() && Printed("already a demo with this name"));
	fake.console.clear();
	Command("bxt_camera_demo_record", { "../run" });
	CHECK(fake.ran.empty() && Printed("Usage: bxt_camera_demo_record"));
	std::this_thread::sleep_for(std::chrono::milliseconds(600));
	draw();
	CHECK(drawn("- demos/") && drawn("    my run"));
	std::filesystem::remove_all(demos);

	// The other buttons.
	for (int i = 0; i < 3; ++i)
		key(K_TAB);
	key('h');
	draw();
	CHECK(cvars["bxt_camera"] == "0" && drawn("Show picture"));
	key('h');
	CHECK(cvars["bxt_camera"] == "1");
	key('k');
	draw();
	CHECK(drawn("Locked the camera"));
	key('k');
	draw();
	CHECK(drawn("isn't locked anymore"));
	key('c');
	draw();
	fake.console.clear();
	Command("bxt_camera_switch");
	CHECK(Printed("The whole screen shows the player's view."));
	draw();
	key(K_ESCAPE);

	// In a demo, where this game doesn't use the mouse.
	Command("bxt_camera_add", { "X n" });
	Command("bxt_camera_previous");
	demo_playing = 1;
	key('x');
	Command("bxt_camera_menu");
	draw();
	key(K_UPARROW);
	DrawFrame();
	mouse_x = mouse_y = -1000;
	DrawFrame();
	mouse_x = 60;
	mouse_y = 64 + 24 + 10;
	DrawFrame();
	key(K_MOUSE1);
	draw();
	CHECK(IsSelected("Cameras") && IsSelected("X n"));
	demo_playing = 0;
	DrawFrame();

	Detour<void __cdecl()>("client:HUD_VidInit")();
	draw();
	CHECK(!drawn("Cameras"));
	game_turns = true;
	Command("bxt_camera_remove");
	Command("bxt_camera_remove");
	DrawFrame();
}

// What a new player sees, without the settings that the other tests use.
namespace camera
{
	extern std::map<std::string, CameraList> cameras;
	bool MenuHasMouse();
}

// What the player did last can be taken back.
static void TestUndo()
{
	auto& cvars = fake.cvars;
	const auto old = cvars;
	SavedCamera one{ "m", "one", { 1, 2, 3, 4, 5, 90 }, { { "distance", 150 } } };
	const auto with = [&](auto change) {
		auto other = one;
		change(other);
		return std::vector<SavedCamera>{ other };
	};
	const std::vector<SavedCamera> start = { one };
	CHECK(Difference(start, start).empty() && Difference(start, with([](SavedCamera& c) { c.settings["distance"] = 150.0001; })).empty());
	CHECK(Difference(start, {}) == "removing the camera \"one\"" && Difference({}, start) == "adding the camera \"one\"");
	CHECK(Difference({}, { one, one }) == "adding 2 cameras");
	CHECK(Difference(start, with([](SavedCamera& c) { c.name = "two"; })) == "renaming the camera \"one\" to \"two\"");
	CHECK(Difference(start, with([](SavedCamera& c) { c.values[0] = 9; })) == "moving the camera \"one\"");
	CHECK(Difference(start, with([](SavedCamera& c) { c.values[5] = 60; })) == "changing the field of view of the camera \"one\"");
	CHECK(Difference(start, with([](SavedCamera& c) { c.settings["distance"] = 200; })) == "changing the settings of the camera \"one\"");
	CHECK(Difference(start, with([](SavedCamera& c) { c.settings["locked"] = 1; })) == "locking the camera \"one\"");
	CHECK(Difference(start, with([](SavedCamera& c) { c.path = Path(); c.path->points.push_back({}); })) == "changing the campath of the camera \"one\"");
	CHECK(Difference(start, with([](SavedCamera& c) { c.follow = Follow(); c.follow->mode = Follow::Mode::LOOK; })) == "changing what the camera \"one\" follows");

	GoToMap("undo1");
	const auto settle = [] {
		for (int i = 0; i < 4; ++i) {
			std::this_thread::sleep_for(std::chrono::milliseconds(215));
			DrawFrame();
		}
	};
	const auto names = [] {
		std::string all;
		for (const auto& camera : cameras["undo1"].All())
			all += camera.name + " ";
		return all;
	};
	settle();
	fake.console.clear();
	Command("bxt_camera_undo");
	CHECK(Printed("There's nothing to undo.") && !CanUndo());
	Command("bxt_camera_add", { "a" });
	Command("bxt_camera_undo"); // Right after it, without waiting.
	CHECK(names().empty() && Printed("Took back adding the camera \"a\"."));
	Command("bxt_camera_redo");
	CHECK(names() == "a ");
	settle();
	Command("bxt_camera_add", { "b" });
	settle();
	cvars["bxt_camera_fov"] = "55";
	settle();
	Command("bxt_camera_follow", { "player", "behind" });
	settle();
	Command("bxt_camera_rename", { "c" });
	settle();
	Command("bxt_camera_remove");
	settle();
	CHECK(names() == "a " && CanUndo());
	fake.console.clear();
	Command("bxt_camera_undo");
	CHECK(names() == "a c " && Printed("removing the camera \"c\"") && cameras["undo1"].All()[1].follow.mode == Follow::Mode::BEHIND && cameras["undo1"].All()[1].fov == 55);
	// A camera that moves by itself is no change.
	view_x = 500;
	settle();
	view_x = 11;
	Command("bxt_camera_undo");
	CHECK(names() == "a b " && Printed("renaming the camera \"b\" to \"c\""));
	Command("bxt_camera_undo");
	CHECK(cameras["undo1"].All()[1].follow.mode == Follow::Mode::OFF);
	Command("bxt_camera_undo");
	CHECK(cameras["undo1"].All()[1].fov != 55);
	Command("bxt_camera_redo");
	CHECK(cameras["undo1"].All()[1].fov == 55);
	// After a new change, there's nothing to do again.
	Command("bxt_camera_lock");
	fake.console.clear();
	Command("bxt_camera_redo");
	CHECK(Printed("There's nothing to redo."));
	Command("bxt_camera_undo");
	CHECK(Printed("locking the camera"));
	RemoveCameras();
	cvars["bxt_camera_fov"] = "90";
	// Another map has its own changes.
	GoToMap("undo2");
	fake.console.clear();
	Command("bxt_camera_undo");
	CHECK(Printed("There's nothing to undo."));
	GoToMap("undo1");
	Command("bxt_camera_undo");
	CHECK(!names().empty());
	RemoveCameras();
	GoToMap("c1a0");
	RemoveCameras();
	for (const auto& cvar : old)
		cvars[cvar.first] = cvar.second;
}

// The guide in the game, like after the first start.
static void TestGuideInGame()
{
	auto& cvars = fake.cvars;
	const auto old = cvars;
	const auto key = [](int key, int down) { Detour<void __cdecl(int, int)>("engine:Key_Event")(key, down); };
	const auto drawn = [](const std::string& text) {
		fake.drawn.clear();
		DrawFrame();
		return fake.drawn.find(text) != std::string::npos;
	};
	CHECK(first_cvars.at("bxt_camera_guide_step") == "0");
	RemoveCameras();
	cvars["bxt_camera_guide_step"] = "0";
	cvars["bxt_camera_menu_keys"] = "";
	cvars["bxt_camera_buttons_position"] = cvars["bxt_camera_controls_position"] = "";
	CHECK(drawn("Welcome to the camera plugin") && drawn("Hold ALT"));
	// The key for the pointer works without any pinned menu.
	CHECK(!MenuHasMouse());
	key(K_ALT, 1);
	CHECK(MenuHasMouse());
	key(K_ALT, 0);
	CHECK(!MenuHasMouse());
	cvars["bxt_camera_hide_hud"] = "1";
	CHECK(!drawn("Welcome"));
	cvars["bxt_camera_hide_hud"] = "0";
	Command("bxt_camera_guide");
	CHECK(cvars["bxt_camera_guide_step"] == "1" && drawn("Your keybinds"));
	cvars["bxt_camera_guide_step"] = "2";
	drawn("");
	Command("bxt_camera_add", { "one" });
	CHECK(drawn("Here is your new camera.") && drawn("MOUSE3"));
	cvars["bxt_camera_guide_step"] = "3";
	drawn("");
	// It shows the page that it's about.
	CHECK(!drawn("This camera follows you.") && drawn("Field of view") && drawn("Search"));
	Command("bxt_camera_follow", { "player" });
	CHECK(drawn("This camera follows you."));
	cvars["bxt_camera_guide_step"] = "4";
	drawn("");
	CHECK(!drawn("Search"));
	Command("bxt_camera_freecam");
	CHECK(drawn("To stop:"));
	Command("bxt_camera_freecam");
	CHECK(drawn("Your own view is back."));
	cvars["bxt_camera_guide_step"] = "6";
	drawn("");
	CHECK(drawn("This is the tab \"Demos\".") && drawn("Search"));
	cvars["bxt_camera_guide_step"] = "7";
	drawn("");
	CHECK(!drawn("Search"));
	// The player opened this one.
	Command("bxt_camera_demo_menu");
	cvars["bxt_camera_guide_step"] = "4";
	drawn("");
	CHECK(drawn("Search"));
	Command("bxt_camera_demo_menu");
	cvars["bxt_camera_guide_step"] = "8";
	CHECK(drawn("You're ready"));
	Command("bxt_camera_guide");
	CHECK(cvars["bxt_camera_guide_step"] == "-1" && !drawn("Skip guide"));
	RemoveCameras();
	// Without a camera, the menu has the first steps.
	cvars["bxt_camera_menu_keys"] = WHOLE_MENU_KEYS;
	Command("bxt_camera_menu");
	CHECK(drawn("No camera on this map yet. Start with:") && drawn("Follows you or stands still") && drawn("Then you can:"));
	Command("bxt_camera_menu");
	for (const auto& cvar : old)
		cvars[cvar.first] = cvar.second;
}

static void TestFirstMenus()
{
	auto& cvars = fake.cvars;
	const auto key = [](int key, int down = 2) {
		if (down)
			Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 1);
		if (down != 1)
			Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 0);
	};
	const auto drawn = [](const std::string& text) {
		fake.drawn.clear(); fake.selected.clear();
		DrawFrame();
		return fake.drawn.find(text) != std::string::npos;
	};
	RemoveCameras();
	const auto old = cvars;
	for (const auto name : { "bxt_camera_menu_simple", "bxt_camera_menu_keys", "bxt_camera_buttons_position", "bxt_camera_controls_position",
			"bxt_camera_buttons_layout", "bxt_camera_buttons_columns", "bxt_camera_controls_columns", "bxt_camera_demos_position" })
		cvars[name] = first_cvars.at(name);
	CHECK(cvars["bxt_camera_menu_simple"] == "0");
	cvars["bxt_camera_menu_simple"] = "1";

	// Both groups are pinned, with only what works without a camera.
	CHECK(drawn("Controls") && drawn("Freecam") && drawn("Hide picture") && drawn("Hide HUD") && drawn("New camera") && drawn("Place last preset"));
	CHECK(!drawn("Switch view") && !drawn("Next camera") && !drawn("Record video") && !drawn("Lock camera") && !drawn("Demos"));
	Command("bxt_camera_add", { "one" });
	CHECK(drawn("Switch view") && drawn("Record video") && drawn("Lock camera") && !drawn("Next camera") && !drawn("Previous camera") && !drawn("Turn with mouse"));
	Command("bxt_camera_add", { "two" });
	Command("bxt_camera_add", { "three" });
	CHECK(drawn("Next camera") && drawn("Previous camera"));
	{
		// What the plugin writes is at the top, and not under the pinned menus or the picture. These are all for a small screen.
		const bxt_screen small = { 640, 480, 16 };
		const std::string note = "The demo is paused", longer = "This is a long text with many words for a small screen like this one.";
		const auto width = [](const std::string& text) { return static_cast<int>(text.size()) * 7; };
		text_places.clear();
		drawn("");
		const int pins = std::min(text_places["Controls"].first, text_places["Cameras"].first) - 10;
		CHECK(pins > 200 && pins < 320); // Both groups are there, so only a part of the screen is free.
		const auto check = [&](const std::string& text, const Area& picture) {
			text_places.clear();
			DrawInfo(small, picture, 10, { text });
			CHECK(!text_places.empty());
			// If the picture is there too, it's below both.
			const int left = picture.width > 0 ? 640 : pins;
			for (const auto& line : text_places) {
				const Area area{ line.second.first, line.second.second, width(line.first), 16 };
				CHECK(area.x >= 10 && area.x + area.width <= left && !Overlap(area, picture) && !Overlap(area, { 300, 220, 40, 40 }) && area.y + 16 <= 400);
			}
		};
		check(note, {});
		CHECK(text_places[note].second == 10 && text_places[note].first > 100); // Away from cl_showfps.
		check(longer, {});
		CHECK(text_places.size() == 3);
		check(note, { 10, 10, 320, 150 });
		// A picture that covers everything has the text on it.
		text_places.clear();
		DrawInfo(small, { 0, 0, 640, 480 }, 10, { note });
		CHECK(text_places[note].second == 10);
		// Too long for one line.
		std::string words;
		for (int i = 0; i < 40; ++i)
			words += "word" + std::to_string(i) + " ";
		text_places.clear();
		DrawInfo(small, {}, 10, { words });
		CHECK(text_places.size() > 1);
		for (const auto& line : text_places)
			CHECK(line.second.first >= 10 && line.second.first + width(line.first) <= pins);
		// The name in a picture at the top is at its lower edge, where neither cl_showfps nor the health is.
		Command("bxt_camera_next");
		cvars["bxt_camera_size"] = "0.25";
		cvars["bxt_camera_position"] = "topleft";
		text_places.clear();
		DrawFrame();
		CHECK(text_places.count("Camera: one") && text_places["Camera: one"].second == 10 + 120 - 5 - 16);
		cvars["bxt_camera_position"] = "bottomright";
		text_places.clear();
		DrawFrame();
		CHECK(text_places.count("Camera: one") && text_places["Camera: one"].second == 480 - 10 - 120 + 5);
		cvars["bxt_camera_position"] = "topleft";
		Command("bxt_camera_previous");
	}
	Command("bxt_camera_follow", { "player", "behind" });
	CHECK(drawn("Turn with mouse") && !drawn("Rename") && !drawn("Save as new") && !drawn("Make default"));

	// The game has the mouse until the player holds Alt, and the menu says that.
	Command("bxt_camera_menu");
	CHECK(drawn("Hold ALT to use the menu.") && drawn("Search"));
	key(K_ALT, 1);
	CHECK(!drawn("Hold ALT to use the menu."));
	// The simple settings, and all of them.
	const auto simple = [&] { return drawn("Distance") && drawn("Smoothness") && !drawn("Steady in jumps") && !drawn("Starting and stopping"); };
	CHECK(simple());
	// The search finds the others, and then their part has all of them until the player goes somewhere else.
	const auto search = [&](const std::string& text) {
		key('i');
		for (const char letter : text)
			key(letter == ' ' ? K_SPACE : letter);
		drawn("");
		key(K_ENTER);
	};
	// Every slider can get to 0, also if its lowest value isn't a multiple of its step.
	search("tilt up/down");
	cvars["bxt_camera_follow_tilt"] = "-4";
	drawn("");
	CHECK(IsSelected("Tilt up/down"));
	key(K_RIGHTARROW);
	CHECK(std::stof(cvars["bxt_camera_follow_tilt"]) == 0);
	key(K_LEFTARROW);
	CHECK(std::stof(cvars["bxt_camera_follow_tilt"]) == -5);
	cvars["bxt_camera_follow_tilt"] = "0";
	drawn("");
	search("steady in jumps");
	CHECK(drawn("Steady in jumps") && IsSelected("Steady in jumps"));
	key(K_TAB);
	Command("bxt_camera_menu");
	Command("bxt_camera_menu");
	Command("bxt_camera_menu");
	CHECK(simple());
	key('o');
	CHECK(drawn("Options") && IsSelected("Options"));
	search("crosshair");
	CHECK(drawn("Where you aim") && IsSelected("Crosshair"));
	search("settings in the menu");
	CHECK(drawn("Simple only shows the settings") && drawn("Position") && !drawn("All settings"));
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_menu_simple"] == "0" && drawn("Position") && !drawn("Simple settings"));
	// The options for how good videos look.
	search("video size");
	CHECK(IsSelected("Video size") && drawn("- Quality") && drawn("Save sound as") && drawn("Like the game") && drawn("Bitrate (Mbit/s)") && drawn("Automatic"));
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_record_height"] == "2160" && drawn("2160p (4K)"));
	key(K_LEFTARROW);
	CHECK(cvars["bxt_camera_record_height"] == "0");
	cvars["bxt_camera_record_height"] = "900";
	CHECK(drawn("900p"));
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_record_height"] == "0");
	search("quality is set by");
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_record_quality"] == "75");
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_record_quality"] == "0");
	search("video format");
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_record_codec"] == "h265" && drawn("H.265"));
	search("made by");
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_record_encoder"] == "nvenc");
	// Its header closes it.
	for (int i = 0; i < 7; ++i)
		key(K_UPARROW);
	CHECK(drawn("- Quality") && IsSelected("- Quality"));
	key(K_ENTER);
	CHECK(drawn("+ Quality") && !drawn("Video size") && drawn("Save sound as"));
	search("video size");
	CHECK(drawn("- Quality") && IsSelected("Video size"));
	key('o');
	CHECK(drawn("Steady in jumps"));
	// The button below the list does the same, also with a key. The tab for demos has nothing for it.
	CHECK(drawn("Simple settings"));
	const auto old_keys = cvars["bxt_camera_menu_keys"];
	cvars["bxt_camera_menu_keys"] += " simple=F4";
	key(K_F1 + 3);
	CHECK(cvars["bxt_camera_menu_simple"] == "1" && drawn("All settings") && simple());
	cvars["bxt_camera_menu_keys"] = old_keys;
	Command("bxt_camera_demo_menu");
	CHECK(!drawn("All settings"));
	Command("bxt_camera_menu");
	// What has no button is in the list of a right click, and the search shows it there.
	search("make default");
	CHECK(drawn("Use defaults") && drawn("Rename") && drawn("right click on a camera"));
	key(K_ESCAPE);
	key(K_ESCAPE);
	key(K_ALT, 0);
	CHECK(!drawn("Search"));

	// The commands for a start, with the keys that they have.
	const auto old_binding = fake.client.Key_LookupBinding;
	cvars["bxt_camera_open_keys"] = "cameras=NONE";
	fake.console.clear();
	Command("bxt_camera_help");
	CHECK(Printed("hold ALT and MOUSE3 and move the mouse") && Printed("bxt_camera_menu ") && Printed("bxt_camera_record ") && Printed("bind F8 bxt_camera_menu"));
	cvars["bxt_camera_open_keys"] = "";
	fake.client.Key_LookupBinding = [](const char* command) -> const char* { return std::string(command) == "bxt_camera_menu" ? "F7" : nullptr; };
	// The plugin keeps a bind that was already there.
	std::this_thread::sleep_for(std::chrono::milliseconds(1050));
	DrawFrame();
	CHECK(cvars["bxt_camera_open_keys"] == "cameras=F7");
	fake.console.clear();
	Command("bxt_camera_help");
	CHECK(Printed("(F7)") && Printed("Press F7 for the menu") && !Printed("bind F8"));
	fake.client.Key_LookupBinding = old_binding;

	RemoveCameras();
	for (const auto& cvar : old)
		cvars[cvar.first] = cvar.second;
	key(K_ESCAPE);
	key(K_ESCAPE);
	key(K_ALT, 0);
	CHECK(!drawn("Search"));
}

static void TestVideo()
{
	// The top row is white, and the video is two pixels wide.
	std::vector<uint8_t> pixels(3 * 3 * 4), converted;
	std::fill(pixels.begin() + 3 * 4, pixels.end(), static_cast<uint8_t>(255));
	VideoFormat format;
	format.width = format.height = 2;
	ToNv12(pixels, 3, format, converted);
	CHECK((converted == std::vector<uint8_t>{ 235, 235, 235, 235, 128, 128 }));
	// Red.
	pixels.assign(3 * 3 * 4, 0);
	for (size_t i = 2; i < pixels.size(); i += 4)
		pixels[i] = 255;
	ToNv12(pixels, 3, format, converted);
	CHECK(Near(converted[0], 63) && Near(converted[4], 102) && Near(converted[5], 240));

	for (const double game_fps : { 20.0, 59.9, 60.0, 100.0, 1000.0 }) {
		FrameClock clock(60);
		CHECK(clock.Advance(5) == 1);
		int frames = 1;
		for (int i = 0; i < game_fps * 10; ++i)
			frames += clock.Advance(1 / game_fps);
		CHECK(std::abs(frames - 601) <= 1);
	}
	// Every frame of the game is one of the video.
	FrameClock clock(60);
	bool same = true;
	for (int i = 0; i < 600; ++i)
		same &= clock.Advance(0.016667) == 1;
	CHECK(same);
	CHECK(clock.Advance(0) == 0 && clock.Advance(-1) == 0);
	CHECK(clock.Advance(100) == 60);
}

static void TestRecording(const std::filesystem::path& folder)
{
	const auto videos = folder / "videos";
	Command("bxt_camera_remove");
	DrawFrame();
	fake.console.clear();
	Command("bxt_camera_record");
	CHECK(Printed("There's no camera on this map"));
	Command("bxt_camera_set", { "0", "0", "0", "0", "0" });
	fake.cvars["bxt_camera_size"] = "0.5";
	fake.cvars["bxt_camera_position"] = "topleft";
	DrawFrame();
	for (const auto name : { "a/b", "..\\up", "what?" }) {
		fake.console.clear();
		Command("bxt_camera_record", { name });
		CHECK(Printed("Usage: bxt_camera_record"));
	}

	// Without ffmpeg.exe, the player gets to know where it is. That goes away if they don't want it.
	const auto drawn = [](const std::string& text) {
		fake.drawn.clear(); fake.selected.clear();
		DrawFrame();
		return fake.drawn.find(text) != std::string::npos;
	};
	fake.cvars["bxt_camera_record_ffmpeg"] = "1";
	fake.console.clear();
	Command("bxt_camera_record", { "test" });
	CHECK(Printed("https://www.gyan.dev/ffmpeg/builds/") && drawn("ffmpeg isn't there") && drawn("Get ffmpeg") && drawn("Not now"));
	fake.cvars["bxt_camera_record_ffmpeg"] = "0";
	DrawFrame();
	CHECK(!drawn("ffmpeg isn't there"));
	fake.cvars["bxt_camera_record_ffmpeg"] = "1";
	Command("bxt_camera_record");
	fake.console.clear();
	Command("bxt_camera_ffmpeg");
	CHECK(Printed("https://www.gyan.dev/ffmpeg/builds/") && Printed("ffmpeg-release-essentials.zip"));
	fake_video.steps.clear();

	// At 120 frames in a second, every second one is for the video.
	params.frametime = 1.0f / 120;
	fake.console.clear();
	Command("bxt_camera_record", { "test" });
	CHECK(Printed("Recording the camera's view."));
	fake.drawn.clear(); fake.selected.clear();
	auto& steps = fake_video.steps;
	const std::string corner = "draw 10 230 320 240";
	CHECK(DrawFrame() == 3);
	// The HUD is drawn once more, on the camera's picture, and only after that the picture in the corner.
	CHECK((steps == std::vector<std::string>{ "save", "take", "hud", corner }));
	CHECK(fake.drawn == "Recording 0:00");
	CHECK(params.vieworg[0] == 11 && fake.entities[2].model == &fake.model);
	steps.clear();
	CHECK(DrawFrame() == 1);
	CHECK((steps == std::vector<std::string>{ corner }));
	CHECK(DrawFrame() == 3);
	// The game waits in the menu, and so does the video.
	params.paused = 1;
	for (int i = 0; i < 10; ++i)
		CHECK(DrawFrame() == 1);
	params.paused = 0;
	// Without the picture in the corner.
	fake.cvars["bxt_camera"] = "0";
	DrawFrame();
	steps.clear();
	DrawFrame();
	DrawFrame();
	CHECK((steps == std::vector<std::string>{ "save", "take", "hud" }));
	// Slower than the video.
	params.frametime = 0.1f;
	for (int i = 0; i < 10; ++i)
		CHECK(DrawFrame() == 3);
	fake.console.clear();
	Command("bxt_camera_record");
	CHECK(Printed("Saved the video, 0:01: ") && Printed("test_camera.mp4"));
	CHECK(fake_video.finished && std::abs(fake_video.frames - 63) <= 1 && fake_video.fps == 60);
	CHECK(fake_video.width == 640 && fake_video.height == 480);

	// Without the HUD, there's only the picture.
	fake.cvars["bxt_camera_record_hud"] = "0";
	Command("bxt_camera_record", { "no hud" });
	steps.clear();
	for (int j = 0; j < 3; ++j)
		DrawFrame();
	CHECK(std::count(steps.begin(), steps.end(), "take") > 0 && std::count(steps.begin(), steps.end(), "hud") == 0);
	Command("bxt_camera_record");
	std::filesystem::remove(videos / "no hud_camera.mp4");
	fake.cvars["bxt_camera_record_hud"] = "1";
	CHECK(fake_video.encoder == 0 && !fake_video.h265 && fake_video.quality == 0 && fake_video.bitrate == 20000000);
	DrawFrame();
	CHECK(DrawFrame() == 1);
	fake.cvars["bxt_camera"] = "1";
	DrawFrame();
	steps.clear();
	CHECK(DrawFrame() == 3 && steps.empty());

	// It doesn't replace old videos.
	std::ofstream(videos / "test_camera.mp4") << "old";
	fake.console.clear();
	Command("bxt_camera_record", { "test" });
	CHECK(Printed("There's already a file with this name"));
	std::filesystem::remove(videos / "test_camera.mp4");

	// Another camera is in the same video, and going there takes the time of the video.
	params.frametime = 1.0f / 60;
	fake.cvars["bxt_camera_select_time"] = "0.5";
	Command("bxt_camera_add", { "second" });
	CHECK(fake.cvars["bxt_camera_select_time"] == "0");
	Command("bxt_camera_set", { "5000", "0", "0", "0", "0" });
	fake.console.clear();
	Command("bxt_camera_record");
	DrawFrame();
	Command("bxt_camera_next");
	int frames_until = 0;
	for (float last = 0; frames_until < 100; ++frames_until) {
		DrawFrame();
		const float now = drawn_origins[1];
		if (now < 4000 && now == last)
			break;
		last = now;
	}
	CHECK(frames_until >= 29 && frames_until <= 33);
	Command("bxt_camera_record");
	CHECK(Printed("Saved the video, 0:00: ") && std::abs(fake_video.frames - frames_until) <= 3);
	fake.cvars["bxt_camera_select_time"] = "0";
	// The menu doesn't keep the cameras from switching in a video.
	fake.cvars["bxt_camera_auto_when"] = "1";
	fake.cvars["bxt_camera_auto_seconds"] = "1";
	const auto selected = [](const char* camera) {
		fake.console.clear();
		Command("bxt_camera_status");
		return Printed(camera);
	};
	for (const bool records : { false, true }) {
		if (records)
			Command("bxt_camera_record");
		Command("bxt_camera_menu");
		for (int i = 0; i < 90; ++i)
			DrawFrame();
		CHECK(selected("\"second\" of 2") == records);
		Command("bxt_camera_menu");
	}
	Command("bxt_camera_record");
	Command("bxt_camera_select", { "1" });
	fake.cvars["bxt_camera_auto_when"] = "0";
	DrawFrame();
	Command("bxt_camera_select", { "second" });
	Command("bxt_camera_remove");

	// Other settings.
	fake.cvars["bxt_camera_record_encoder"] = "NVENC";
	fake.cvars["bxt_camera_record_codec"] = "h265";
	fake.cvars["bxt_camera_record_quality"] = "70";
	fake.cvars["bxt_camera_record_height"] = "271";
	const auto short_video = [&] {
		fake.console.clear();
		Command("bxt_camera_record");
		for (int i = 0; i < 5; ++i)
			DrawFrame();
		Command("bxt_camera_record");
	};
	short_video();
	CHECK(Printed("The video is 360x270, H.265, made by a test.") && Printed("Saved the video"));
	CHECK(fake_video.width == 360 && fake_video.height == 270 && fake_video.frames > 0);
	CHECK(fake_video.encoder == 2 && fake_video.h265 && fake_video.quality == 70);
	// It never gets bigger.
	fake.cvars["bxt_camera_record_height"] = "1080";
	fake.cvars["bxt_camera_record_codec"] = "h264";
	short_video();
	CHECK(fake_video.width == 640 && fake_video.height == 480);
	CHECK(Printed("The video is 640x480, H.264, made by a test."));
	fake.cvars["bxt_camera_record_encoder"] = "fast";
	short_video();
	CHECK(Printed("bxt_camera_record_encoder can be auto, gpu, nvenc or cpu.") && !Printed("Recording"));
	fake.cvars["bxt_camera_record_encoder"] = "auto";
	CHECK(fake_video.ffmpeg);
	fake.cvars["bxt_camera_record_codec"] = "mpeg";
	short_video();
	CHECK(Printed("bxt_camera_record_codec can be h264 or h265.") && !Printed("Recording"));
	fake.cvars["bxt_camera_record_codec"] = "h264";
	fake.cvars["bxt_camera_record_quality"] = "0";
	fake.cvars["bxt_camera_record_height"] = "0";

	// The main view, where the camera's picture is drawn like without a video, and then both.
	fake.cvars["bxt_camera_cones"] = "2";
	fake.cvars["bxt_camera_path_show_in_picture"] = "1";
	Command("bxt_camera_add", { "third" });
	const auto has_lines = [] {
		fake.lines.clear();
		fake_drawing.level.clear();
		fake.events[BXT_EVENT_WORLD](nullptr, "", nullptr);
		return !fake.lines.empty();
	};
	const auto record_views = [&](const char* views, const char* hud, const char* sound_file, int frames) {
		fake.cvars["bxt_camera_record_view"] = views;
		fake.cvars["bxt_camera_record_hud"] = hud;
		fake.cvars["bxt_camera_record_sound_file"] = sound_file;
		fake_video.files.clear();
		fake.console.clear();
		Command("bxt_camera_record", { "views" });
		steps.clear();
		CHECK(has_lines() == (*views == '0'));
		CHECK(DrawFrame() == 3);
		const auto first = steps;
		for (int i = 1; i < frames; ++i)
			DrawFrame();
		Command("bxt_camera_record");
		CHECK(has_lines());
		return first;
	};
	DrawFrame();
	using Steps = std::vector<std::string>;
	const std::string both_corner = "draw 10 230 320 240";
	auto& files = fake_video.files;
	CHECK((record_views("1", "1", "0", 20) == Steps{ "screen" }) && Printed("Recording the main view with") && Printed("Saved the video, "));
	CHECK(files.size() == 1 && files["views_player.mp4"].frames >= 20 && files["views_player.mp4"].sound == files["views_player.mp4"].frames * 735u * 2);
	CHECK((record_views("1", "0", "0", 5) == Steps{ "screen" }));
	CHECK((record_views("2", "0", "0", 20) == Steps{ "save", "take", "lines", "screen", both_corner }));
	CHECK(Printed("The videos are 640x480") && Printed("Saved the folder, ") && Printed("views_camera.mp4, ") && Printed("views_player.mp4"));
	CHECK(files.size() == 2 && files["views_camera.mp4"].frames >= 20 && files["views_camera.mp4"].frames == files["views_player.mp4"].frames
		&& files["views_camera.mp4"].sound == files["views_player.mp4"].sound && files["views_camera.mp4"].sound > 0);
	CHECK((record_views("2", "1", "1", 20) == Steps{ "save", "take", "lines", "screen", "hud", both_corner }));
	CHECK(files["views_camera.mp4"].sound == 0 && fake_video.sound_rate == 0 && Printed("views_camera.wav") && !Printed("views_player.wav"));
	const auto wave_seconds = [&](const char* name) {
		std::ifstream file(videos / "views" / name, std::ios::binary);
		const std::string data{ std::istreambuf_iterator<char>(file), {} };
		uint32_t size = 0;
		if (data.size() < 44 || data.compare(0, 4, "RIFF") || data.compare(36, 4, "data"))
			return -1.0;
		std::memcpy(&size, &data[40], 4);
		return size == data.size() - 44 ? size / 4 / 44100.0 : -1.0;
	};
	CHECK(std::abs(wave_seconds("views_camera.wav") - files["views_camera.mp4"].frames / 60.0) < 0.001);
	fake.console.clear();
	Command("bxt_camera_record", { "views" });
	CHECK(Printed("There's already a file with this name") && Printed("views_camera.wav"));
	std::filesystem::remove(videos / "views" / "views_camera.wav");
	fake.cvars["bxt_camera_record_sound_from"] = "1";
	record_views("0", "1", "1", 5);
	CHECK(wave_seconds("views_camera.wav") < 0 && wave_seconds("views_player.wav") > 0);
	std::filesystem::remove(videos / "views" / "views_player.wav");
	// Files for the sound are from both, also with only one video.
	fake.cvars["bxt_camera_record_sound_from"] = "2";
	for (const char* views : { "0", "1", "2" }) {
		record_views(views, "1", "1", 5);
		CHECK(files.size() == (*views == '2' ? 2 : 1) && wave_seconds("views_camera.wav") > 0 && wave_seconds("views_player.wav") == wave_seconds("views_camera.wav"));
		std::filesystem::remove(videos / "views" / "views_camera.wav");
		std::filesystem::remove(videos / "views" / "views_player.wav");
	}
	std::filesystem::remove(videos / "views");
	// Nothing stays there if nothing was recorded.
	Command("bxt_camera_record", { "views" });
	CHECK(std::filesystem::exists(videos / "views"));
	Command("bxt_camera_record");
	std::filesystem::remove(videos / "views" / "views_camera.wav");
	std::filesystem::remove(videos / "views" / "views_player.wav");
	std::filesystem::remove(videos / "views");
	fake.cvars["bxt_camera_record_sound_file"] = "0";
	Command("bxt_camera_record", { "views" });
	Command("bxt_camera_record");
	CHECK(!std::filesystem::exists(videos / "views"));
	// Without a name, it starts with the map, the demo or the folder of demos.
	const auto start_of_name = [&] {
		files.clear();
		Command("bxt_camera_record");
		for (int i = 0; i < 3; ++i)
			DrawFrame();
		Command("bxt_camera_record");
		const auto file = files.empty() ? "" : files.begin()->first;
		// The date has 19 letters.
		return file.size() > 23 ? file.substr(0, file.size() - 23) : "";
	};
	fake.cvars["bxt_camera_record_sound_file"] = "0";
	fake.cvars["bxt_camera_record_view"] = "0";
	CHECK(start_of_name() == "c1a0_camera_");
	fake.cvars["bxt_camera_record_view"] = "1";
	CHECK(start_of_name() == "c1a0_player_");
	fake.cvars["bxt_camera_record_view"] = "2";
	fake.console.clear();
	start_of_name();
	const auto folder_at = fake.console.find("c1a0_20");
	CHECK(folder_at != std::string::npos && fake.console.compare(folder_at + 24, 7, ", with ") == 0);
	for (const auto& entry : std::filesystem::directory_iterator(videos))
		if (entry.path().filename().u8string().find("c1a0_20") == 0)
			std::filesystem::remove(entry.path());
	for (const char* setting : { "bxt_camera_record_sound_from", "bxt_camera_record_view", "bxt_camera_record_sound_file", "bxt_camera_path_show_in_picture" })
		fake.cvars[setting] = "0";
	Command("bxt_camera_remove");
	DrawFrame();

	// Problems stop it, and the camera still works.
	const auto fails = [&](bool& possible, const char* text) {
		possible = false;
		fake.console.clear();
		Command("bxt_camera_record");
		for (int i = 0; i < 1000 && !Printed("The recording stopped"); ++i) {
			DrawFrame();
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		possible = true;
		CHECK(Printed(text));
		DrawFrame();
		CHECK(DrawFrame() == 3);
	};
	fails(fake_video.can_capture, "The recording stopped because the test says so.");
	fails(fake_video.can_encode, "The recording stopped because there is no encoder.");
	fails(fake_video.can_write, "The recording stopped because the video couldn't be written");

	// Another map without a camera, and then the game loads its library again.
	Command("bxt_camera_record");
	DrawFrame();
	fake.level = "maps/c1a1.bsp";
	fake.drawn.clear(); fake.selected.clear();
	DrawFrame();
	CHECK(fake.drawn.find("Recording waits, there's no camera") == 0);
	CHECK(DrawFrame() == 1);
	fake.level = "maps/c1a0.bsp";
	DrawFrame();
	CHECK(DrawFrame() == 3);
	fake.console.clear();
	Detour<void __cdecl()>("client:HUD_Init")();
	CHECK(Printed("Saved the video"));
	fake.console.clear();
	Command("bxt_camera_record");
	Command("bxt_camera_record");
	// Closing the game also stops it.
	Command("bxt_camera_record");
	fake.console.clear();
	Detour<void __cdecl()>("client:HUD_Shutdown")();
	CHECK(Printed("The recording stopped") || Printed("Saved the video"));
	CHECK(Printed("The recording stopped because the camera's view was never drawn."));
	// From TestGameSounds().
	std::filesystem::remove(videos / "sound");
	std::filesystem::remove(videos);
}

struct FakeSounds : Mixer::Game
{
	std::map<std::string, std::vector<uint8_t>> files;
	std::map<int, Vec3> origins;

	bool LoadFile(const std::string& path, std::vector<uint8_t>& file) override
	{
		if (!files.count(path))
			return false;
		file = files[path];
		return true;
	}
	bool EntityOrigin(int entity, Vec3& origin) override
	{
		if (!origins.count(entity))
			return false;
		origin = origins[entity];
		return true;
	}
};

static void TestSound()
{
	Wave wave;
	CHECK(ParseWave(MakeWave(11025, 1, 8, { 128, 255, 0 }, 1), wave));
	CHECK(wave.rate == 11025 && wave.loop == 1 && (wave.samples == std::vector<int16_t>{ 0, 32512, -32768 }));
	CHECK(ParseWave(MakeWave(44100, 2, 16, { 100, 300, -100, -300 }), wave));
	CHECK(wave.loop == -1 && (wave.samples == std::vector<int16_t>{ 200, -200 }));
	auto file = MakeWave(44100, 1, 16, { 1, 2, 3 });
	for (size_t size = 0; size < file.size(); ++size)
		ParseWave(std::vector<uint8_t>(file.begin(), file.begin() + size), wave);
	CHECK(!ParseWave({}, wave));

	Sentences sentences;
	sentences.Load("// comment\r\nHG_ONE hgrunt/clik(p120) squad, go(v50 t30)! \r\n\nC1A0 (p90) one two(p80 e50).\n");
	auto words = sentences.Find("!hg_one");
	CHECK(words.size() >= 4 && words[0].file == "hgrunt/clik.wav" && words[0].pitch == 120 && words[1].pitch == 100);
	CHECK(words[2].file == "hgrunt/_comma.wav" && words[3].file == "hgrunt/go.wav" && words[3].volume == 50);
	words = sentences.Find("!1");
	CHECK(words.size() == 3 && words[0].file == "vox/one.wav" && words[0].pitch == 90 && words[1].pitch == 80 && words[1].end == 50);
	CHECK(sentences.Find("!2").empty() && sentences.Find("!nothing").empty());

	FakeSounds game;
	game.files["sound/a.wav"] = MakeWave(44100, 1, 16, std::vector<int>(1000, 10000));
	game.files["sound/loop.wav"] = MakeWave(44100, 1, 16, std::vector<int>(50, 10000), 10);
	game.files["sound/vox/one.wav"] = game.files["sound/a.wav"];
	game.files["sound/sentences.txt"] = { 'S', ' ', 'o', 'n', 'e', ' ', 'o', 'n', 'e' };
	Mixer mixer(game);
	std::vector<int16_t> out;
	const Vec3 here{ 0, 0, 0 };
	const auto mix = [&](int count, double now = 0) {
		out.clear();
		std::vector<std::vector<int16_t>> all;
		mixer.Mix({ { here, here } }, count, now, all);
		out = all.at(0);
		CHECK(out.size() == static_cast<size_t>(count) * 2);
	};
	const auto sound = [](int entity, int channel, const char* name, Vec3 origin, float attenuation = 0.8f, int flags = 0) {
		SoundStart start;
		start.entity = entity; start.channel = channel; start.name = name; start.origin = origin;
		start.attenuation = attenuation; start.flags = flags;
		return start;
	};
	const auto is = [](int value, int wanted) { return std::abs(value - wanted) <= 2; };

	// Nothing plays before the start.
	mixer.ServerSound(sound(3, 1, "a.wav", here), 0);
	mixer.Begin();
	mix(10);
	CHECK(out[0] == 0);
	// In front, then too far away, then on the left side, which is +y.
	mixer.ServerSound(sound(3, 1, "A.wav", { 625, 0, 0 }), 0);
	mix(10);
	CHECK(is(out[0], 3500) && is(out[1], 3500));
	mixer.ServerSound(sound(3, 1, "a.wav", { 1300, 0, 0 }), 0);
	mix(10);
	CHECK(out[0] == 0 && out[1] == 0);
	mixer.ServerSound(sound(3, 1, "a.wav", { 0, 625, 0 }), 0);
	mix(10);
	CHECK(is(out[0], 7000) && out[1] == 0);
	// The same one again from the client isn't new, but the next is, and replaces it.
	for (int i = 0; i < 3; ++i)
		mixer.ClientSound(sound(3, 1, "a.wav", { 0, -625, 0 }), 0.1);
	mixer.ClientSound(sound(3, 1, "a.wav", { 0, -625, 0 }), 0.1);
	mix(1000);
	CHECK(out[0] == 0 && is(out[1], 7000) && is(out[1999], 7000));
	mix(10);
	CHECK(out[1] == 0);
	// It follows the entity without a jump.
	game.origins[4] = { 0, 625, 0 };
	mixer.ServerSound(sound(4, 1, "a.wav", here), 0);
	mix(10);
	game.origins[4] = { 625, 0, 0 };
	mix(100);
	CHECK(out[0] > 6900 && is(out[198], 3500) && is(out[199], 3500));
	mixer.ServerSound(sound(4, 1, "a.wav", here, 0.8f, 1 << 5), 0);
	mix(10);
	CHECK(out[0] == 0);
	// Many loud sounds don't overflow.
	for (int i = 0; i < 300; ++i)
		mixer.ServerSound(sound(5, 0, "a.wav", here, 0), 0);
	mix(1000);
	CHECK(out[0] == 32767);
	// Speech is one word after the other.
	mixer.ServerSound(sound(5, 2, "!S", here, 0), 0);
	mix(2010);
	CHECK(is(out[0], 7000) && is(out[3990], 7000) && out[4018] == 0);
	// Sounds in the background repeat, start with the recording, and stop with the map.
	mixer.End();
	mixer.ServerSound(sound(6, 6, "loop.wav", here, 0, 1 << 8), 0);
	mixer.ServerSound(sound(6, 6, "a.wav", here, 0), 0);
	mixer.Begin();
	mix(5000, 100);
	CHECK(is(out[0], 7000) && is(out[9999], 7000));
	mixer.Restart();
	mix(10, 100);
	CHECK(is(out[0], 7000));
	mixer.ServerSound(sound(7, 1, "a.wav", here, 0), 100);
	mixer.Reset();
	mix(10, 100);
	CHECK(out[0] == 0);
	// Old short sounds from while the video waited.
	mixer.ServerSound(sound(7, 1, "a.wav", here, 0), 100);
	mix(10, 105);
	CHECK(out[0] == 0);
}

template<typename T>
static T* Hooked(T* target)
{
	const auto it = fake.hooks.find(reinterpret_cast<void*>(target));
	return it == fake.hooks.end() ? target : reinterpret_cast<T*>(it->second);
}

static void TestGameSounds()
{
	const auto start = Detour<void __cdecl(int, int, void*, float*, float, float, int, int)>("engine:S_StartDynamicSound");
	const auto emit = Hooked(GameEmitSound);
	CHECK(emit != GameEmitSound && Hooked(GameEmitAmbient) != GameEmitAmbient && Hooked(GameStopEvent) != GameStopEvent);
	CHECK(Hooked(GamePlayEvent) == GamePlayEvent);
	auto* monster = &fake.edicts[7];

	heard.clear();
	emit(monster, 1, "test/beep.wav", 0.5f, 0.8f, 0, 100);
	CHECK((heard == std::vector<std::string>{ "near test/beep.wav" }));

	// All sounds go into the demo as data, and nothing in the game's own messages changes.
	char name[64] = "test/beep.wav";
	float origin[3] = {};
	DrawFrame();
	demo_data.clear();
	Hooked(GameEmitAmbient)(monster, origin, "test/beep.wav", 1, 0.8f, 0, 100);
	CHECK(demo_data.empty());
	fake.cvars["bxt_camera_demo_everything"] = "1";
	fake.recording_demo = true;
	DrawFrame();
	CHECK(demo_data.size() == 2 && demo_data[0].size() == 5);
	heard.clear();
	monster->v.origin[0] = 100;
	emit(monster, 1, "test/beep.wav", 0.5f, 0.8f, 0, 95);
	CHECK(demo_data.size() == 3 && (heard == std::vector<std::string>{ "near test/beep.wav" }));
	SoundStart sound;
	CHECK(UnpackSound(demo_data[1].data(), static_cast<int>(demo_data[1].size()), sound) == PackedSound::SOUND);
	CHECK(sound.channel == 6 && sound.volume == 1);
	CHECK(UnpackSound(demo_data[2].data(), static_cast<int>(demo_data[2].size()), sound) == PackedSound::SOUND);
	CHECK(sound.entity == 7 && sound.channel == 1 && sound.name == "test/beep.wav" && sound.origin.x == 100 && sound.origin.y == 0);
	CHECK(sound.volume == 0.5f && sound.attenuation == 0.8f && sound.flags == 0 && sound.pitch == 95);
	// Another map in the same demo starts again.
	DrawFrame();
	CHECK(demo_data.size() == 3);
	fake.events[BXT_EVENT_MAP](nullptr, "c1a0", nullptr);
	emit(monster, 1, "test/beep.wav", 1, 0, 0, 100);
	CHECK(demo_data.size() == 3);
	DrawFrame();
	CHECK(demo_data.size() == 4 && demo_data[3].size() == 5);
	emit(monster, 1, "test/beep.wav", 1, 0, 0, 100);
	emit(monster, 1, "!HEV_A1", 1, 0, 0, 100);
	CHECK(demo_data.size() == 5);
	fake.recording_demo = false;
	DrawFrame();
	emit(monster, 1, "test/beep.wav", 1, 0, 0, 100);
	CHECK(demo_data.size() == 5);
	fake.cvars["bxt_camera_demo_everything"] = "0";

	// In a video.
	Command("bxt_camera_set", { "0", "0", "0", "0", "0" });
	DrawFrame();
	bool from_demo = false;
	const auto record = [&](bool with_sound) {
		params.frametime = 1.0f / 60;
		Command("bxt_camera_record", { "sound" });
		if (from_demo)
			for (auto data : demo_data)
				Hooked(GameReadBuffer)(static_cast<int>(data.size()), data.data());
		else if (with_sound)
			start(7, 1, name, origin, 1, 0, 0, 100);
		for (int i = 0; i < 10; ++i)
			DrawFrame();
		Command("bxt_camera_record");
	};
	record(true);
	CHECK(fake_video.sound_rate == 44100 && !fake_video.sound_late && fake_video.loudest > 5000);
	CHECK(fake_video.sound == static_cast<size_t>(fake_video.frames) * 735 * 2);
	record(false);
	CHECK(fake_video.loudest == 0 && fake_video.sound > 0);
	from_demo = true;
	record(true);
	CHECK(fake_video.loudest > 5000);
	from_demo = false;
	// The voice of the suit is only for the player. Each view can have its own sounds.
	const auto suit = [&](const char* from) {
		fake.cvars["bxt_camera_record_view"] = "2";
		fake.cvars["bxt_camera_record_sound_from"] = from;
		fake_video.files.clear();
		std::strcpy(name, "test/fvox/beep.wav");
		record(true);
		std::strcpy(name, "test/beep.wav");
		return std::make_pair(fake_video.files["sound_camera.mp4"].loudest > 5000, fake_video.files["sound_player.mp4"].loudest > 5000);
	};
	CHECK(suit("0") == std::make_pair(false, false) && suit("1") == std::make_pair(true, true) && suit("2") == std::make_pair(false, true));
	fake.cvars["bxt_camera_record_view"] = fake.cvars["bxt_camera_record_sound_from"] = "0";
	heard.clear();
	unsigned char other[] = { 1, 0, 0, 0, 5, 6, 7, 8 };
	Hooked(GameReadBuffer)(sizeof(other), other);
	Hooked(GameReadBuffer)(2, other);
	CHECK((heard == std::vector<std::string>{ "other data", "other data" }));
	fake.cvars["bxt_camera_record_sound"] = "0";
	record(true);
	CHECK(fake_video.sound_rate == 0 && fake_video.sound == 0);
	fake.cvars["bxt_camera_record_sound"] = "1";
	fake.events[BXT_EVENT_MAP](nullptr, "c1a0", nullptr);
	fake_video = {};
}

// The presets that follow entities and projectiles, and a click on a view of the grid.
static void TestFollowPresets()
{
	auto& cvars = fake.cvars;
	const auto old_cvars = cvars;
	const auto old_params = params;
	const auto old_entities = fake.entities;
	const auto command = [](const char* name, std::vector<const char*> args = {}) {
		fake.console.clear();
		Command(name, args);
	};
	RemoveCameras();
	cvars["bxt_camera_select_time"] = cvars["bxt_camera_default_select_time"] = "0";
	cvars["bxt_camera_default_smooth"] = "0";
	cvars["bxt_camera_default_distance"] = "150";
	cvars["bxt_camera_fov"] = "90";
	const auto zombie = std::make_unique<model_t>(), rocket_model = std::make_unique<model_t>(), grenade_model = std::make_unique<model_t>();
	std::strcpy(zombie->name, "models/zombie.mdl");
	std::strcpy(rocket_model->name, "models/rpgrocket.mdl");
	std::strcpy(grenade_model->name, "models/w_grenade.mdl");
	for (const auto model : { zombie.get(), rocket_model.get(), grenade_model.get() })
		model->type = mod_studio;
	const auto put = [](int index, model_t* model, float x, float y, int movetype, int owner = 0) -> cl_entity_t& {
		auto& entity = fake.entities[index];
		entity = {};
		entity.index = index;
		entity.model = model;
		entity.origin[0] = x;
		entity.origin[1] = y;
		entity.curstate.movetype = movetype;
		entity.curstate.owner = owner;
		return entity;
	};
	params.frametime = 0.1f;
	// These entities are there in the next frames.
	const auto draw = [](std::vector<int> indexes, int frames = 2) {
		for (int i = 0; i < frames; ++i) {
			const auto add = Detour<int __cdecl(int, cl_entity_t*, char*)>("client:HUD_AddEntity");
			for (const int index : indexes)
				add(ET_NORMAL, &fake.entities[index], fake.entities[index].model->name);
			DrawFrame();
		}
	};
	// The player looks along 22 degrees, and a zombie is there.
	const double yaw = 22 * 3.14159265 / 180;
	const float ahead_x = static_cast<float>(std::cos(yaw)), ahead_y = static_cast<float>(std::sin(yaw));
	put(8, zombie.get(), view_x + 300 * ahead_x, 300 * ahead_y, MOVETYPE_FLY);
	// Without a camera yet.
	draw({ 8 });
	command("bxt_camera_add_preset", { "follow an entity" });
	CHECK(Printed("Added the camera \"Follow an entity\". It moves behind entity 8 (models/zombie.mdl)."));
	command("bxt_camera_add_preset", { "watch an entity" });
	CHECK(Printed("It looks at entity 8 (models/zombie.mdl)."));
	// A saved one follows what the player aims at then, and not always the same entity.
	command("bxt_camera_save_preset", { "my entity" });
	command("bxt_camera_add_preset");
	CHECK(Printed("my entity: Yours: Stands and looks at what you aim at") && Printed("Follow your projectiles: Follows behind what you shoot or throw"));
	RemoveCameras();
	// With nothing there, the camera waits for it.
	fake.entities[8].origin[0] = -5000;
	draw({ 8 });
	command("bxt_camera_add_preset", { "follow an entity" });
	CHECK(Printed("Aim at a monster") && Selected() && Selected()->follow.mode == Follow::Mode::OFF);
	fake.entities[8].origin[0] = view_x + 300 * ahead_x;
	draw({ 8 });
	std::this_thread::sleep_for(std::chrono::milliseconds(350));
	draw({ 8 });
	CHECK(Selected()->follow.entity == 8 && Selected()->follow.mode == Follow::Mode::BEHIND);
	command("bxt_camera_remove_preset", { "my entity" });
	RemoveCameras();

	// Projectiles. A grenade that lies there for picking it up isn't one.
	put(12, grenade_model.get(), view_x + 50, 0, MOVETYPE_TOSS);
	draw({ 12 });
	command("bxt_camera_add_preset", { "follow your projectiles" });
	CHECK(Selected() && Selected()->follow.what == Follow::What::PROJECTILES && !Selected()->orbit.on);
	CHECK(cvars["bxt_camera_follow_distance"] == "80" && cvars["bxt_camera_follow_stop"] == "0");
	cvars["bxt_camera_follow_smooth"] = "0";
	cvars["bxt_camera_follow_height"] = "0";
	fake.entities[12].origin[0] += 10;
	draw({ 12 });
	const float stood = drawn_origins[1];
	CHECK(Near(stood, view_x) && Selected()->shot.entity == 0 && Selected()->Entity() == 0);
	const int player = game->LocalPlayer()->index;
	auto& rocket = put(13, rocket_model.get(), view_x, 40, MOVETYPE_FLY, player);
	const auto fly = [&](cl_entity_t& entity, float x, float y, std::vector<int> indexes) {
		for (int i = 0; i < 4; ++i) {
			entity.origin[0] += x;
			entity.origin[1] += y;
			draw(indexes, 1);
		}
	};
	draw({ 12, 13 });
	// It flies along the y axis, and the camera is behind it and looks there. The model itself looks somewhere else.
	rocket.angles[1] = 200;
	fly(rocket, 0, 100, { 12, 13 });
	CHECK(Selected()->shot.entity == 13 && Selected()->Entity() == 13);
	CHECK(Near(Selected()->place.origin.x, view_x) && Near(Selected()->place.origin.y, rocket.origin[1] - 80) && Near(Selected()->place.angles.y, 90));
	// One from somebody else, and a second one of the player, while the first one still flies.
	auto& other = put(14, rocket_model.get(), view_x, 0, MOVETYPE_FLY);
	auto& grenade = put(15, grenade_model.get(), view_x, 0, MOVETYPE_BOUNCE, player);
	draw({ 12, 13, 14, 15 });
	for (int i = 0; i < 4; ++i) {
		rocket.origin[1] += 100;
		fly(i % 2 ? other : grenade, 50, 0, { 12, 13, 14, 15 });
	}
	CHECK(Selected()->shot.entity == 13);
	// The first one is gone, and the other one of the player still flies.
	grenade.origin[0] += 100;
	draw({ 12, 14, 15 }, 1);
	fly(grenade, 100, 0, { 12, 14, 15 });
	CHECK(Selected()->shot.entity == 15 && Near(Selected()->place.origin.x, grenade.origin[0] - 80) && Near(Selected()->place.angles.y, 0));
	// While that lies still, the camera stays with it, until there's a new one.
	draw({ 12, 15 }, 8);
	CHECK(Selected()->shot.entity == 15);
	auto& second = put(13, rocket_model.get(), view_x, 40, MOVETYPE_FLY, player);
	draw({ 12, 13, 15 });
	fly(second, 0, 100, { 12, 13, 15 });
	CHECK(Selected()->shot.entity == 13);
	// It stays where the last one was. The grenade comes into view again, but it isn't new.
	const auto last = Selected()->place;
	draw({ 12 }, 3);
	draw({ 12, 15 }, 3);
	CHECK(Selected()->shot.entity == 0 && Near(Selected()->place.origin.y, last.origin.y));
	command("bxt_camera_list");
	CHECK(Printed("moves behind your projectiles"));
	command("bxt_camera_follow", { "projectiles" });
	CHECK(Printed("The camera looks at your projectiles. It waits for your next one."));
	command("bxt_camera_save_preset", { "my shots" });
	command("bxt_camera_add_preset", { "my shots" });
	CHECK(Selected()->follow.what == Follow::What::PROJECTILES && Selected()->follow.mode == Follow::Mode::LOOK);
	command("bxt_camera_remove_preset", { "my shots" });
	RemoveCameras();
	SavedCamera read;
	CHECK(ParseCamera("a b 1 2 3 4 5 60 follow behind projectiles \"\" demo \"some\"", read) && read.follow->what == Follow::What::PROJECTILES
		&& read.belongs.owner == "some" && CameraLine(read).find("follow behind projectiles \"\" demo") != std::string::npos);

	// The grid. Two views are next to each other in the middle, and nothing is pinned.
	cvars["bxt_camera_buttons_position"] = cvars["bxt_camera_controls_position"] = cvars["bxt_camera_demos_position"] = cvars["bxt_camera_own_menus"] = "";
	cvars["bxt_camera_guide_step"] = "-1";
	cvars["bxt_camera_menu_keys"] = "pointer=ALT";
	cvars["bxt_camera_game_keys"] = "0";
	const auto key = [](int key, int down) {
		game_key = 0;
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, down);
	};
	const auto click = [&] {
		key(K_MOUSE1, 1);
		const int got = game_key;
		key(K_MOUSE1, 0);
		draw({});
		return got;
	};
	usercmd_t cmd = {};
	const float* const old_turn = game_turns_by;
	const auto point = [&](float x, float y) {
		float turn[2] = { y * 0.02f * 3, -x * 0.022f * 3 };
		game_turns_by = turn;
		reinterpret_cast<decltype(&GameCreateMove)>(fake.hooks[reinterpret_cast<void*>(GameCreateMove)])(0.01f, &cmd, 1);
		game_turns_by = old_turn;
	};
	const bool old_turns = std::exchange(game_turns, false);
	const auto old_setting = fake.client.pfnGetCvarFloat;
	fake.client.pfnGetCvarFloat = [](char* name) { return std::string(name) == "m_yaw" ? 0.022f : std::string(name) == "m_pitch" ? 0.02f : 3.0f; };
	command("bxt_camera_add", { "left" });
	command("bxt_camera_add", { "right" });
	draw({});
	// Alt is only for the plugin while there's something to click.
	key(K_ALT, 1);
	CHECK(game_key == K_ALT);
	key(K_ALT, 0);
	command("bxt_camera_grid");
	draw({});
	CHECK(click() == K_MOUSE1 && Selected()->name == "right");
	key(K_ALT, 1);
	CHECK(game_key == 0);
	draw({});
	point(-100, 0);
	const int rectangles = fake_drawing.rectangles;
	draw({}, 1);
	const int with_frame = fake_drawing.rectangles - rectangles;
	CHECK(click() == 0 && Selected()->name == "left");
	point(200, 0);
	CHECK(click() == 0 && Selected()->name == "right");
	// Above both views there's nothing.
	point(-200, -200);
	const int before = fake_drawing.rectangles;
	draw({}, 1);
	CHECK(with_frame == fake_drawing.rectangles - before + 4);
	CHECK(click() == 0 && Selected()->name == "right");
	key(K_ALT, 0);
	CHECK(click() == K_MOUSE1);
	// The open menu covers the views below it, but not the others.
	cvars["bxt_camera_menu_keys"] = "pointer=NONE";
	cvars["bxt_camera_menu_position"] = "1 1";
	Command("bxt_camera_menu");
	draw({});
	float x, y;
	point(2000, 2000);
	point(-20, -20);
	draw({});
	CHECK(!PointsBesideMenus(x, y));
	point(-2000, -2000);
	draw({});
	CHECK(PointsBesideMenus(x, y) && x == 0 && y == 0);
	Command("bxt_camera_menu");
	command("bxt_camera_grid");
	draw({});

	// Picking an entity with the pointer. The zombie is in the middle, and the others are at both sides of it.
	cvars["bxt_camera_menu_position"] = "";
	RemoveCameras();
	draw({});
	const auto barney = std::make_unique<model_t>(), glow = std::make_unique<model_t>();
	std::strcpy(barney->name, "models/barney.mdl");
	std::strcpy(glow->name, "sprites/glow.spr");
	barney->type = mod_studio;
	const auto beside = [&](int index, model_t* model, double degrees) {
		const double way = yaw + degrees * 3.14159265 / 180;
		put(index, model, static_cast<float>(view_x + 300 * std::cos(way)), static_cast<float>(300 * std::sin(way)), MOVETYPE_FLY);
	};
	beside(8, zombie.get(), 0);
	beside(12, barney.get(), 20);
	beside(13, barney.get(), -30);
	beside(14, glow.get(), 0);
	const std::vector<int> all = { 8, 12, 13, 14 };
	const auto see = [&] {
		draw(all, 1);
		fake.events[BXT_EVENT_WORLD](nullptr, "", nullptr);
		draw(all, 1);
		fake.events[BXT_EVENT_WORLD](nullptr, "", nullptr);
	};
	const auto shows = [&](const std::string& text) {
		fake.drawn.clear();
		draw(all, 1);
		return fake.drawn.find(text) != std::string::npos;
	};
	const auto press = [&](int which) {
		key(which, 1);
		const int got = game_key;
		key(which, 0);
		see();
		return got;
	};
	// The pointer also works in the picture in the corner, so that has to be out of the way.
	cvars["bxt_camera_size"] = "0.1";
	command("bxt_camera_add", { "picks" });
	command("bxt_camera_follow", { "pick", "behind" });
	CHECK(Printed("Now click what the camera should follow."));
	see();
	see();
	CHECK(pick::Active() && MenuHasMouse() && shows("zombie (entity 8)"));
	// The player can still walk.
	CHECK(press('w') == 'w' && pick::Active());
	CHECK(press(K_MOUSE1) == 0 && !pick::Active() && !MenuHasMouse() && !MenuOpen());
	CHECK(Selected()->follow.entity == 8 && Selected()->follow.mode == Follow::Mode::BEHIND);
	// The wheel goes through all of them, but not to sprites.
	command("bxt_camera_follow", { "off" });
	command("bxt_camera_follow", { "pick" });
	see();
	see();
	CHECK(press(K_MWHEELDOWN) == 0 && shows("barney (entity 12)"));
	CHECK(press(K_MWHEELDOWN) == 0 && shows("barney (entity 13)"));
	CHECK(press(K_MWHEELDOWN) == 0 && shows("zombie (entity 8)"));
	CHECK(press(K_MWHEELUP) == 0 && shows("barney (entity 13)"));
	// With the pointer somewhere else, it's what is there.
	const float pixels = static_cast<float>(320 * std::tan(20 * 3.14159265 / 180));
	point(-pixels, 0);
	CHECK(shows("barney (entity 12)"));
	point(0, -200);
	CHECK(!shows("(entity") && press(K_MOUSE1) == 0 && pick::Active());
	// A right click or Esc changes nothing.
	CHECK(press(K_MOUSE1 + 1) == 0 && !pick::Active() && Selected()->follow.mode == Follow::Mode::OFF);
	// The presets of the menu do the same, and the menu comes back after that.
	Command("bxt_camera_menu");
	see();
	command("bxt_camera_add_preset", { "watch an entity" });
	see();
	see();
	CHECK(pick::Active() && !MenuOpen() && Selected()->follow.mode == Follow::Mode::OFF);
	press(K_ESCAPE);
	CHECK(!pick::Active() && MenuOpen() && Selected()->follow.mode == Follow::Mode::OFF);
	command("bxt_camera_follow", { "pick" });
	see();
	see();
	press(K_MOUSE1);
	CHECK(MenuOpen() && Selected()->follow.entity == 8 && Selected()->follow.mode == Follow::Mode::LOOK);
	// The click isn't the key of the menu.
	press(K_MOUSE1);
	CHECK(MenuOpen());
	// The list goes back to the entity that the camera had, but only for this camera.
	const auto selected = [&](const std::string& name) { shows(""); return IsSelected(name); };
	fake.selected.clear();
	GoToName(press, [&](const std::string& name) { fake.selected.clear(); return selected(name); }, "Follow");
	press(K_RIGHTARROW);
	CHECK(Selected()->follow.what == Follow::What::PROJECTILES);
	press(K_RIGHTARROW);
	CHECK(Selected()->follow.mode == Follow::Mode::OFF);
	press(K_RIGHTARROW);
	CHECK(Selected()->follow.mode != Follow::Mode::OFF && Selected()->follow.Player());
	press(K_RIGHTARROW);
	CHECK(Selected()->follow.entity == 8 && shows("Entity 8, zombie"));
	command("bxt_camera_add", { "another" });
	see();
	GoToName(press, [&](const std::string& name) { fake.selected.clear(); return selected(name); }, "Follow");
	press(K_RIGHTARROW);
	press(K_RIGHTARROW);
	CHECK(Selected()->name == "another" && Selected()->follow.mode == Follow::Mode::OFF && shows("An entity, none picked yet"));
	Command("bxt_camera_menu");
	// It works in the camera's own view too, which is looked from the other side here.
	RemoveCameras();
	command("bxt_camera_add", { "whole" });
	Selected()->place.angles.y += 20;
	cvars["bxt_camera_select_time"] = "0";
	command("bxt_camera_switch");
	see();
	see();
	command("bxt_camera_follow", { "pick" });
	see();
	see();
	CHECK(shows("barney (entity 12)"));
	press(K_MOUSE1);
	CHECK(!pick::Active() && Selected()->follow.entity == 12);
	command("bxt_camera_switch");
	command("bxt_camera_follow", { "pick" });
	see();
	// It stops when the camera is gone.
	RemoveCameras();
	see();
	see();
	CHECK(!pick::Active() && !MenuHasMouse());
	RemoveCameras();
	params = old_params;
	fake.entities = old_entities;
	fake.client.pfnGetCvarFloat = old_setting;
	game_turns = old_turns;
	projectiles::Forget();
	last_visible.clear();
	// The plugin has pointers to these, so they have to stay where they are.
	for (const auto& cvar : old_cvars)
		cvars[cvar.first] = cvar.second;
	DrawFrame();
}

// Clicking what the plugin draws in the level.
static void TestClicks()
{
	auto& cvars = fake.cvars;
	const auto old_cvars = cvars;
	const auto old_setting = fake.client.pfnGetCvarFloat;
	const float* const old_turn = game_turns_by;
	const bool old_turns = std::exchange(game_turns, false);
	fake.client.pfnGetCvarFloat = [](char* name) { return std::string(name) == "m_yaw" ? 0.022f : std::string(name) == "m_pitch" ? 0.02f : 3.0f; };
	RemoveCameras();
	cvars["bxt_camera_buttons_position"] = "1 0";
	cvars["bxt_camera_controls_position"] = cvars["bxt_camera_demos_position"] = cvars["bxt_camera_own_menus"] = "";
	cvars["bxt_camera_guide_step"] = "-1";
	cvars["bxt_camera_menu_keys"] = "pointer=ALT";
	cvars["bxt_camera_select_time"] = "0";
	cvars["bxt_camera_cones"] = "2";
	cvars["bxt_camera_path_show"] = "1";
	cvars["bxt_camera_size"] = "0.1";
	cvars["bxt_camera_position"] = "bottomleft";
	cvars["bxt_camera_auto"] = "0";
	const auto see = [&] {
		for (int i = 0; i < 2; ++i) {
			DrawFrame();
			fake.events[BXT_EVENT_WORLD](nullptr, "", nullptr);
		}
		DrawFrame();
	};
	const auto key = [&](int which, int down) {
		Detour<void __cdecl(int, int)>("engine:Key_Event")(which, down);
		see();
	};
	usercmd_t cmd = {};
	const auto point = [&](float x, float y) {
		float turn[2] = { y * 0.02f * 3, -x * 0.022f * 3 };
		game_turns_by = turn;
		reinterpret_cast<decltype(&GameCreateMove)>(fake.hooks[reinterpret_cast<void*>(GameCreateMove)])(0.01f, &cmd, 1);
		game_turns_by = old_turn;
		see();
	};
	const auto shows = [&](const std::string& text) {
		fake.drawn.clear();
		DrawFrame();
		return fake.drawn.find(text) != std::string::npos;
	};
	const double yaw = 22 * 3.14159265 / 180;
	// In front of the player, by so many degrees to the left.
	const auto ahead = [&](double degrees, double distance) {
		const double way = yaw + degrees * 3.14159265 / 180;
		return Vec3{ static_cast<float>(view_x + distance * std::cos(way)), static_cast<float>(distance * std::sin(way)), player_view.origin.z };
	};
	const auto length = [](const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); };
	const float pixels = static_cast<float>(320 * std::tan(20 * 3.14159265 / 180));

	Command("bxt_camera_add", { "far" });
	Selected()->place = Place{ ahead(-20, 300), { 0, 22, 0 } };
	Command("bxt_camera_add", { "near" });
	Selected()->place = Place{ ahead(-20, 200), { 0, 22, 0 } };
	Command("bxt_camera_add", { "mine" });
	Selected()->place = Place{ ahead(30, 300), { 0, 22, 0 } };
	Selected()->path.points = { PathPoint{ Place{ ahead(-10, 300), {} }, 90, 0 }, PathPoint{ Place{ ahead(-20, 250), {} }, 90, 3 } };
	const int mine = Selected()->id;
	see();
	key(K_ALT, 1);
	// To the top left corner, and from there to the middle of the screen.
	const auto move_to = [&](float x, float y) {
		point(-2000, -2000);
		point(x, y);
	};
	move_to(320, 240);
	float x, y;
	CHECK(PointsBesideMenus(x, y) && Near(x, 320) && Near(y, 240));
	CHECK(!shows("Point 1") && !shows("Camera \"near\""));
	key(K_MOUSE1, 1);
	key(K_MOUSE1, 0);
	CHECK(Selected()->id == mine);

	// A point that's at a camera comes before it. A click selects it, but doesn't move it.
	move_to(320 + pixels, 240);
	CHECK(shows("Point 2"));
	const auto before = Selected()->path.points[1].place.origin;
	key(K_MOUSE1, 1);
	CHECK(click::Holds() && Selected()->path.current == 1);
	key(K_MOUSE1, 0);
	CHECK(!click::Holds() && Selected()->id == mine && length(before, Selected()->path.points[1].place.origin) == 0);

	// Dragging it to the middle. It stays as far in front of the player, whose view is turned a bit to the side here.
	key(K_MOUSE1, 1);
	point(-pixels, 0);
	const double depth = 250 * std::cos(20 * 3.14159265 / 180);
	CHECK(length(Selected()->path.points[1].place.origin, ahead(0, depth)) < 6);
	CHECK(shows("mouse wheel: closer or farther"));
	key(K_MWHEELUP, 1);
	key(K_MWHEELUP, 0);
	CHECK(length(Selected()->path.points[1].place.origin, ahead(0, depth * 1.1)) < 6);
	key(K_MOUSE1, 0);
	point(30, 60);
	CHECK(length(Selected()->path.points[1].place.origin, ahead(0, depth * 1.1)) < 6);
	// It never changes its time, and the other point stays.
	CHECK(Selected()->path.points[1].time == 3 && length(Selected()->path.points[0].place.origin, ahead(-10, 300)) == 0);

	// A locked camera keeps its points.
	Selected()->locked = true;
	move_to(320, 240);
	key(K_MOUSE1, 1);
	point(50, 0);
	CHECK(!click::Holds() && length(Selected()->path.points[1].place.origin, ahead(0, depth * 1.1)) < 6 && shows("is locked"));
	key(K_MOUSE1, 0);
	Selected()->locked = false;

	// Without points that are shown, it's the camera. The closer one is right in front of the other one.
	cvars["bxt_camera_path_show"] = "0";
	move_to(320, 240);
	CHECK(!shows("Point 2"));
	move_to(320 + pixels, 240);
	CHECK(shows("Camera \"") && !shows("Point"));
	key(K_MOUSE1, 1);
	key(K_MOUSE1, 0);
	CHECK(Selected()->id != mine && !shows("Point"));

	// A cone counts too, and not only the camera itself.
	Command("bxt_camera_add", { "side" });
	Selected()->place = Place{ ahead(30, 300), { 0, 22, 0 } };
	Command("bxt_camera_select", { "far" });
	see();
	move_to(320 - static_cast<float>(320 * std::tan(30 * 3.14159265 / 180)) + 25, 240);
	CHECK(shows("Camera \"side\""));
	key(K_MOUSE1, 1);
	key(K_MOUSE1, 0);
	CHECK(Selected()->name == "side");
	// Cameras that aren't drawn can't be clicked.
	Command("bxt_camera_select", { "mine" });
	cvars["bxt_camera_cones"] = "0";
	see();
	key(K_MOUSE1, 1);
	key(K_MOUSE1, 0);
	CHECK(Selected()->id == mine && !shows("Camera \"near\""));


	// The camera's view on the whole screen has the points too, but the grid has no lines, so it only selects views.
	RemoveCameras();
	cvars["bxt_camera_buttons_position"] = "";
	cvars["bxt_camera_path_show_in_picture"] = "1";
	Command("bxt_camera_add", { "left" });
	Selected()->place = Place{ ahead(0, 0), { 0, 22, 0 } };
	Selected()->path.points = { PathPoint{ Place{ ahead(0, 100), {} }, 90, 0 } };
	Command("bxt_camera_add", { "right" });
	Command("bxt_camera_grid");
	see();
	move_to(160, 240);
	for (int i = 0; i < 2; ++i) {
		CHECK(!shows("Point 1"));
		key(K_MOUSE1, 1);
		CHECK(!click::Holds());
		key(K_MOUSE1, 0);
		CHECK(Selected()->name == "left");
	}
	Command("bxt_camera_grid");
	key(K_ALT, 0);
	cvars["bxt_camera_buttons_position"] = "1 0";
	Command("bxt_camera_switch");
	see();
	key(K_ALT, 1);
	move_to(320, 240);
	CHECK(shows("Point 1"));
	key(K_MOUSE1, 1);
	CHECK(click::Holds());
	point(-160, 0);
	key(K_MOUSE1, 0);
	CHECK(length(Selected()->path.points[0].place.origin, ahead(26.565, 111.8)) < 1);
	Command("bxt_camera_switch");
	key(K_ALT, 0);
	RemoveCameras();
	fake.client.pfnGetCvarFloat = old_setting;
	game_turns = old_turns;
	for (const auto& cvar : old_cvars)
		cvars[cvar.first] = cvar.second;
	DrawFrame();
}

// In demos, the keys of the buttons work without the key for the pointer.
static void TestKeysInDemos()
{
	auto& cvars = fake.cvars;
	const auto old_cvars = cvars;
	RemoveCameras();
	cvars["bxt_camera_menu_keys"] = "pointer=ALT";
	cvars["bxt_camera_buttons_position"] = "1 0";
	cvars["bxt_camera_controls_position"] = "beside";
	cvars["bxt_camera_demos_position"] = cvars["bxt_camera_own_menus"] = "";
	cvars["bxt_camera_game_keys"] = "0";
	cvars["bxt_camera_guide_step"] = "-1";
	cvars["bxt_camera"] = "1";
	Command("bxt_camera_add", { "one" });
	DrawFrame();
	// Returns whether the game got the key.
	const auto press = [&](int which, const char* binding = "") {
		const auto event = Detour<int __cdecl(int, int, const char*)>("client:HUD_Key_Event");
		const bool got = event(1, which, binding) != 0;
		event(0, which, binding);
		DrawFrame();
		return got;
	};
	const auto shown = [&] { return cvars["bxt_camera"]; };
	press('h');
	CHECK(shown() == "1");
	demo_playing = 1;
	DrawFrame();
	press('h');
	CHECK(shown() == "0");
	// A key for shooting does nothing in a demo, but others that are held stay.
	press('h', "+attack");
	CHECK(shown() == "1");
	press('h', "+showscores");
	CHECK(shown() == "1");
	// The same with the open menu, where a click still needs the pointer.
	Command("bxt_camera_menu");
	DrawFrame();
	press('h');
	CHECK(MenuOpen() && shown() == "0");
	press('h');
	press(K_MOUSE1);
	press(K_ENTER);
	CHECK(MenuOpen() && !MenuHasMouse() && shown() == "1");
	Command("bxt_camera_menu");
	demo_playing = 0;
	DrawFrame();
	press('h');
	CHECK(shown() == "1");
	RemoveCameras();
	for (const auto& cvar : old_cvars)
		cvars[cvar.first] = cvar.second;
	DrawFrame();
}

// Demos are recorded by Bunnymod XT, which goes on in another file after loading a save.
static void TestRecordingDemos()
{
	const auto demos = demo::GameFolder() / "demos";
	const auto record = [](const char* name) {
		fake.ran.clear();
		fake.console.clear();
		Command("bxt_camera_demo_record", { name });
	};
	record("some run");
	CHECK(fake.ran == "bxt_autorecord \"demos/some run\"" && Printed("Recording the demo demos/some run_1."));
	std::ofstream(demos / "some run_2.dem") << "demo";
	record("some run");
	CHECK(fake.ran.empty() && Printed("already a demo with this name"));
	record("some");
	CHECK(fake.ran == "bxt_autorecord \"demos/some\"");
	std::filesystem::remove(demos / "some run_2.dem");
	std::error_code ignored;
	std::filesystem::remove(demos, ignored);

	// While a save loads, the engine has no entities, and its address for the player is only the size of the ones before it.
	fake.recording_demo = true;
	DrawFrame();
	const auto old_player = fake.client.GetLocalPlayer;
	fake.client.GetLocalPlayer = [] { return reinterpret_cast<cl_entity_t*>(sizeof(cl_entity_t)); };
	CHECK(!game->LocalPlayer());
	fake.recording_demo = false;
	fake.ran.clear();
	fake.events[BXT_EVENT_MAP](nullptr, "c1a0", nullptr);
	for (int i = 0; i < 5; ++i)
		fake.events[BXT_EVENT_FRAME](nullptr, "", nullptr);
	CHECK(fake.ran.empty());
	fake.client.GetLocalPlayer = old_player;
	DrawFrame();
}

static void TestDemo()
{
	const auto send = Detour<int __cdecl(entity_state_t*, int, edict_t*, edict_t*, int, int, unsigned char*)>("server:AddToFullPack");
	const auto sent = [&] {
		send(nullptr, 1, nullptr, &fake.edicts[1], 0, 1, player_pvs);
		return send(nullptr, 7, nullptr, &fake.edicts[1], 0, 0, player_pvs);
	};
	const auto key = reinterpret_cast<void*>(GameMessageBegin);
	Command("bxt_camera_remove");
	DrawFrame();
	fake.recording_demo = true;
	CHECK(!sent() && !fake.hooks.count(key));
	fake.cvars["bxt_camera_demo_everything"] = "1";
	DrawFrame();
	CHECK(sent() && fake.hooks.count(key));
	const auto begin = reinterpret_cast<decltype(&GameMessageBegin)>(fake.hooks[key]);
	const auto goes_to = [&](int destination) {
		begin(destination, 23, nullptr, nullptr);
		return fake.destination;
	};
	CHECK(goes_to(MSG_PVS) == MSG_BROADCAST && goes_to(MSG_PAS) == MSG_BROADCAST);
	CHECK(goes_to(MSG_PVS_R) == MSG_ALL && goes_to(MSG_PAS_R) == MSG_ALL);
	CHECK(goes_to(MSG_ONE) == MSG_ONE && goes_to(MSG_ONE_UNRELIABLE) == MSG_ONE_UNRELIABLE);
	fake.recording_demo = false;
	CHECK(!sent() && goes_to(MSG_PVS) == MSG_PVS);
}

namespace camera
{
	extern std::vector<PlacedCamera> unused_cameras;
	// In pages.hpp, which has a struct with the name of a function from here.
	bool DemoAsked();
	std::string RenameDemo(const std::string& path, const std::string& name);
	std::string DeleteDemo(const std::string& path);
}

// Saves for demos and folders.
static void TestBelongs()
{
	namespace fs = std::filesystem;
	using To = Belongs::To;
	const auto add_text = Detour<void __cdecl(const char*)>("engine:Cbuf_AddText");
	const auto play = [&](const char* name, const char* map) {
		if (name)
			add_text((std::string("playdemo \"") + name + "\"\n").c_str());
		fake.level = std::string("maps/") + map + ".bsp";
		StartDemo();
		for (int i = 0; i < 5; ++i)
			DemoFrame();
	};
	const auto stop = [] { GoToMap("d1"); };
	const fs::path demos = "demos for the tests/fun/easy";
	fs::create_directories(demos);
	WriteDemo(demos / "run_1.dem", true);
	WriteDemo(demos / "run_4.dem", true);
	const SavePlace demo{ { To::DEMO, "fun/easy/run_1" }, "" }, folder{ { To::FOLDER, "fun/easy" }, "" };
	GoToMap("d1");
	CHECK(CameraCount() == 0 && PossiblePlaces().size() == 1);
	Command("bxt_camera_add", { "mine" });
	Command("bxt_camera_set", { "1", "1", "1", "0", "0" });
	fake.console.clear();
	Command("bxt_camera_save_for", { "demo", "x" });
	Command("bxt_camera_save_for", { "demo" });
	CHECK(Printed("This only works while a demo plays.") && Printed("Usage: bxt_camera_save_for"));

	// Without a save for the demo, it's the cameras of the map.
	play("fun/easy/run_1", "d1");
	CHECK(CameraCount() == 1 && UsedPlace() == SavePlace({ {}, "d1" }));
	const auto places = PossiblePlaces();
	CHECK(places.size() == 4 && places[0] == demo && places[1] == folder && places[3].belongs.to == To::MAP);
	// A video is called like the demo.
	fake.console.clear();
	Command("bxt_camera_record");
	DemoFrame();
	DemoFrame();
	Command("bxt_camera_record");
	CHECK(Printed("run_1_camera_20") && !Printed("easy_run_1"));

	// Saving for the demo takes the cameras of both maps, and copies the demo.
	play(nullptr, "d2");
	Command("bxt_camera_add", { "door" });
	Command("bxt_camera_set", { "2", "2", "2", "0", "0" });
	fake.console.clear();
	Command("bxt_camera_save_for", { "demo", "Showcase" });
	CHECK(Printed("Saved \"Showcase\" for the demo fun/easy/run_1."));
	auto save = saves->Find(demo, "Showcase");
	CHECK(save && save->cameras.size() == 2 && fs::exists(saves->DemoCopy("fun/easy/run_1")) && fs::exists(demos / "run_1.dem"));
	CHECK(UsedPlace() == demo && CameraCount() == 1 && Listed("door at 2 2 2"));
	play(nullptr, "d1");
	CHECK(CameraCount() == 1 && Listed("mine at 1 1 1"));
	// Changes there don't touch the ones for the map.
	Command("bxt_camera_set", { "7", "7", "7", "0", "0" });
	stop();
	CHECK(CameraCount() == 1 && Listed("mine at 1 1 1"));
	CHECK(saves->Find(demo, Saves::AUTOMATIC) && saves->Find(demo, "Showcase")->cameras[0].values[0] != 7);
	play("FUN\\EASY\\RUN_1.dem", "d1");
	CHECK(Listed("mine at 7 7 7") && SetupChanged());
	Command("bxt_camera_load", { "Showcase" });
	CHECK(Listed("mine at 1 1 1") && !SetupChanged());

	// One for the whole folder, with a camera that follows the player on all maps. No demos are copied for it.
	play("fun/easy/run_4", "d2");
	Command("bxt_camera_add", { "me" });
	Command("bxt_camera_follow", { "player", "behind" });
	Command("bxt_camera_save_for", { "folder", "Whole run" });
	CHECK(UsedPlace() == folder && saves->Find(folder, "Whole run") && !fs::exists(saves->DemoCopy("fun/easy/run_4")));
	CHECK(saves->FolderOf(folder).filename() == "Whole run");
	play("fun/easy/run_7", "d5");
	CHECK(UsedPlace() == folder && CameraCount() == 1 && Listed("(selected), moves behind the player"));
	CHECK(std::abs(drawn_origins[1] - params.vieworg[0]) > 50 && std::abs(drawn_origins[1] - params.vieworg[0]) < 200);
	// It moves by itself, which isn't a change.
	params.vieworg[0] += 300;
	DemoFrame();
	stop();
	CHECK(!saves->Find(folder, Saves::AUTOMATIC));
	// The demo's own save comes first, and other folders have none of them.
	play("fun/easy/run_1", "d1");
	CHECK(UsedPlace() == demo && UsedSave() == "Showcase");
	play("fun/run_3", "d1");
	CHECK(UsedPlace().belongs.to == To::MAP && Listed("mine at 1 1 1"));
	// The player can use the other one, which stays until the game ends.
	play("fun/easy/run_1", "d1");
	Command("bxt_camera_load", { "Whole run" });
	CHECK(UsedPlace() == folder && Listed("me"));
	stop();
	play("fun/easy/run_1", "d1");
	CHECK(UsedPlace() == folder);
	Command("bxt_camera_load", { "Showcase" });
	CHECK(UsedPlace() == demo);

	// The saves stay with their demo when it gets another name. The one that plays can't be changed.
	CHECK(RenameDemo("fun/easy/run_1", "best") == "This demo plays now." && DeleteDemo("fun/easy/run_1") == "This demo plays now.");
	stop();
	for (const auto name : { "", "a/b", "..", "a:b", " a", "a ", "a\"b" })
		CHECK(RenameDemo("fun/easy/run_1", name) == "This name can't be used for a file.");
	CHECK(RenameDemo("fun/easy/run_1", "run_4") == "There's already a demo with this name.");
	CHECK(RenameDemo("fun/easy/run_5", "x") == "The demo isn't there anymore.");
	CHECK(RenameDemo("fun/easy/run_1", "run_1") == "" && RenameDemo("fun/easy/run_1", "the best") == "");
	CHECK(fs::exists(demos / "the best.dem") && !fs::exists(demos / "run_1.dem"));
	CHECK(saves->In(demo).empty() && saves->Find({ { To::DEMO, "fun/easy/the best" }, "" }, "Showcase"));
	play("fun/easy/the best", "d1");
	CHECK(UsedSave() == "Showcase" && CameraCount() == 1);
	stop();
	CHECK(RenameDemo("fun/easy/the best", "run_1") == "");
	// Deleting asks first.
	DemoAsked();
	CHECK(DeleteDemo("fun/easy/run_4").find("Click again") == 0 && DemoAsked() && !DemoAsked() && fs::exists(demos / "run_4.dem"));
	CHECK(DeleteDemo("fun/easy/run_1").find("Click again") == 0 && DeleteDemo("fun/easy/run_4").find("Click again") == 0);
	CHECK(DeleteDemo("fun/easy/run_4") == "Deleted \"fun/easy/run_4\"." && !fs::exists(demos / "run_4.dem") && fs::exists(demos / "run_1.dem"));
	fs::remove_all("demos for the tests/fun");
	RemoveCameras();

	// The demos in the main folder, and new cameras that belong there.
	fake.cvars["bxt_camera_default_belongs_to"] = "folder";
	play("run_9", "d1");
	CHECK(UsedPlace() == SavePlace({ { To::FOLDER, "" }, "" }) && CameraCount() == 0);
	Command("bxt_camera_add", { "all" });
	stop();
	Command("bxt_camera_add", { "here" });
	CHECK(CameraCount() == 1 && Listed("1. here"));
	play("run_8", "d1");
	CHECK(CameraCount() == 1 && Listed("1. all"));
	RemoveCameras();
	fake.cvars["bxt_camera_default_belongs_to"] = "map";
	stop();
	RemoveCameras();
	GoToMap("c1a0");
	RemoveCameras();
}

// The kinds of cameras, and the keys of the menu while it's closed.
namespace camera
{
	extern std::optional<Glide::View> shown;
}

// Where the last picture was drawn from.
static Vec3 CameraAngles()
{
	return camera::shown ? camera::shown->place.angles : Vec3{};
}

static void TestKinds(const std::filesystem::path& file)
{
	auto& cvars = fake.cvars;
	const auto key = [](int key, int down = 2) {
		game_key = 0;
		if (down)
			Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 1);
		if (down != 1)
			Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 0);
	};
	const auto drawn = [](const char* text) {
		fake.drawn.clear(); fake.selected.clear();
		DrawFrame();
		return fake.drawn.find(text) != std::string::npos;
	};
	const auto selected = [&](const std::string& text) { return !drawn("nothing has this text") && IsSelected(text); };
	const auto command = [](const char* name, std::vector<const char*> args = {}) {
		fake.console.clear();
		Command(name, args);
	};
	const auto list = [&] {
		command("bxt_camera_list");
		return fake.console;
	};
	const auto has = [&](const char* text) { return list().find(text) != std::string::npos; };
	demo_playing = 0;
	console_open = false;
	tells_game = true;
	std::filesystem::remove(file);
	RemoveCameras();
	cvars["bxt_camera_fov"] = "90";
	cvars["bxt_camera_default_distance"] = "150";

	command("bxt_camera_add_kind");
	CHECK(Printed("Usage: bxt_camera_add_preset <preset>") && Printed("Third person: Follows behind you") && Printed("Free camera that follows: Stands and looks at you"));
	command("bxt_camera_add_kind", { "third", "PERSON" });
	CHECK(Printed("Added the camera \"Third person\". Your mouse turns it while the menu is closed."));
	CHECK(has("1. Third person") && has("moves behind the player"));
	command("bxt_camera_orbit");
	CHECK(Printed("The mouse is for the player again"));
	command("bxt_camera_add_kind", { "third person" });
	command("bxt_camera_menu");
	CHECK(drawn("Stop turning") && drawn("Lock camera"));
	command("bxt_camera_menu");
	command("bxt_camera_add_kind", { "free camera that follows" });
	// Only for the ones that can be turned like that.
	command("bxt_camera_menu");
	CHECK(!drawn("Turn with mouse") && !drawn("Stop turning") && drawn("Lock camera"));
	command("bxt_camera_menu");
	CHECK(has("2. Third person 2") && has("3. Free camera that follows") && has("(selected), looks at the player"));
	command("bxt_camera_add_kind", { "nothing" });
	CHECK(Printed("There's no camera preset with the name \"nothing\"."));

	// Your own ones.
	command("bxt_camera_select", { "1" });
	cvars["bxt_camera_follow_distance"] = "80";
	cvars["bxt_camera_follow_side"] = "45";
	cvars["bxt_camera_fov"] = "70";
	command("bxt_camera_save_preset", { "Third person" });
	CHECK(Printed("is always the same"));
	command("bxt_camera_save_preset", { "from the side" });
	CHECK(Printed("Saved the camera preset \"from the side\".") && std::filesystem::exists(file));
	RemoveCameras();
	cvars["bxt_camera_fov"] = "90";
	command("bxt_camera_add_kind", { "from the side" });
	CHECK(cvars["bxt_camera_follow_distance"] == "80" && cvars["bxt_camera_follow_side"] == "45" && cvars["bxt_camera_fov"] == "70");
	CHECK(has("moves behind the player"));
	command("bxt_camera_remove_preset", { "free camera" });
	CHECK(Printed("This preset is always there."));

	// The wheel, while the key for it is held. Up is closer.
	key(K_MWHEELUP);
	CHECK(cvars["bxt_camera_follow_distance"] == "80" && game_key == K_MWHEELUP);
	key(K_ALT, 1);
	CHECK(game_key == K_ALT);
	key(K_MWHEELUP);
	CHECK(cvars["bxt_camera_follow_distance"] == "70" && game_key == 0 && drawn("Distance: 70"));
	for (int i = 0; i < 9; ++i)
		key(K_MWHEELUP);
	CHECK(cvars["bxt_camera_follow_distance"] == "0");
	key(K_MWHEELDOWN);
	CHECK(cvars["bxt_camera_follow_distance"] == "10");
	command("bxt_camera_follow", { "off" });
	key(K_MWHEELDOWN);
	CHECK(cvars["bxt_camera_fov"] == "75" && drawn("Field of view: 75"));
	key(K_ALT, 0);
	key(K_MWHEELDOWN);
	CHECK(cvars["bxt_camera_fov"] == "75" && game_key == K_MWHEELDOWN);

	// The other keys only work in the game if the player wants that.
	key('f');
	CHECK(game_key == 'f');
	Command("bxt_camera_menu");
	CHECK(drawn("Search") && IsSelected("Cameras"));
	key('o');
	GoToName(key, selected, "    General", K_PGUP, K_PGDN);
	GoToName(key, selected, "When keybinds work");
	key(K_ENTER);
	CHECK(cvars["bxt_camera_game_keys"] == "1" && drawn("Always"));
	key('o');
	key(K_ESCAPE);
	CHECK(!drawn("When keybinds work"));
	fake.console.clear();
	key('f');
	CHECK(game_key == 0 && Printed("You fly a temporary camera.") && drawn("Freecam"));
	key('f');
	CHECK(game_key == 0 && Printed("You control the player again.") && !drawn("Freecam"));
	key('p');
	CHECK(drawn("Added the camera"));
	// The player still walks, and other keys do the same as before.
	key('d');
	CHECK(game_key == 'd');
	key('y');
	CHECK(game_key == 'y');
	key(K_TAB);
	CHECK(game_key == K_TAB);
	// Demo keys only while a demo plays.
	key(',');
	CHECK(game_key == ',');
	console_open = true;
	key('p');
	CHECK(game_key == 0 && !Printed("Placed the camera\nPlaced"));
	console_open = false;

	// A new camera, with the number of the kind.
	RemoveCameras();
	key('l', 2);
	CHECK(drawn("Load") && IsSelected("Saves"));
	key(K_ESCAPE);
	key('k');
	CHECK(drawn("There's no camera on this map."));
	key('n');
	CHECK(drawn("Add this preset") && drawn("Third person") && drawn("Yours: Follows behind you") && !drawn("Save as a preset"));
	key('2');
	CHECK(!drawn("Add this preset") && has("1. Free camera at") && !has("follows"));
	key('n');
	CHECK(drawn("Save as a preset"));
	key(K_MWHEELDOWN);
	key(K_ENTER);
	CHECK(has("2. Third person") && !drawn("Add this preset"));
	command("bxt_camera_orbit");

	// In the menu it goes on with the settings of the new one.
	key('y');
	Command("bxt_camera_menu");
	key('n');
	key('n');
	CHECK(drawn("Search") && IsSelected("Cameras") && IsSelected("Third person 2") && drawn("Your mouse turns it while the"));
	key('n');
	key('8');
	CHECK(drawn("New name: ") && drawn("Enter saves the camera's settings as a preset"));
	for (const char letter : std::string("mine"))
		key(letter);
	key(K_ENTER);
	CHECK(drawn("mine") && drawn("Add this preset") && !drawn("New name"));
	// Removing one of the player's own.
	for (int i = 0; i < 4; ++i)
		key(K_UPARROW);
	key(K_DEL);
	// The ones of the plugin can't be removed, so they have no button for it.
	CHECK(!drawn("Remove preset") && !drawn("Removed the camera preset") && drawn("mine"));
	for (int i = 0; i < 4; ++i)
		key(K_DOWNARROW);
	CHECK(drawn("Remove preset"));
	key(K_DEL);
	CHECK(drawn("Removed the camera preset \"mine\".") && !drawn("mine\n"));
	key(K_ESCAPE);
	CHECK(!drawn("Add this preset"));
	// The mouse turned it, which is saved too.
	command("bxt_camera_save_preset", { "turns" });
	RemoveCameras();
	command("bxt_camera_add_kind", { "turns" });
	CHECK(Printed("Your mouse turns it"));

	// The last preset again. While the player flies a camera, the new one only stays there.
	RemoveCameras();
	command("bxt_camera_add_preset", { "Third person" });
	command("bxt_camera_place_last");
	CHECK(Printed("Added the camera \"Third person 2\". Your mouse turns it") && cvars["bxt_camera_last_preset"] == "Third person");
	command("bxt_camera_orbit");
	command("bxt_camera_control");
	CHECK(Printed("You control the camera."));
	command("bxt_camera_place_last");
	CHECK(Printed("Added the camera \"Third person 3\".") && !Printed("Your mouse turns it"));
	CHECK(CameraCount() == 3 && ListText().find("(selected)") > ListText().find("2. ") && ListText().find("(selected)") < ListText().find("3. "));
	command("bxt_camera_control");
	CHECK(!Printed("You control the camera."));
	// The preset can be gone.
	cvars["bxt_camera_last_preset"] = "removed";
	command("bxt_camera_place_last");
	CHECK(Printed("Added the camera \"Free camera\".") && cvars["bxt_camera_last_preset"] == "Free camera");

	cvars["bxt_camera_game_keys"] = "0";
	RemoveCameras();
	command("bxt_camera_add_kind", { "free camera" });

	// The detached buttons stay without the menu, and their keys work in the game.
	const float* const old_turn = game_turns_by;
	float turn[2] = {};
	usercmd_t cmd = {};
	const auto point = [&](float x, float y) {
		turn[0] = y * 0.02f * 3;
		turn[1] = -x * 0.022f * 3;
		game_turns_by = turn;
		reinterpret_cast<decltype(&GameCreateMove)>(fake.hooks[reinterpret_cast<void*>(GameCreateMove)])(0.01f, &cmd, 1);
		game_turns_by = old_turn;
	};
	key('h');
	CHECK(game_key == 'h' && !drawn("Freecam"));
	cvars["bxt_camera_buttons_position"] = "0.5 1";
	key('h');
	CHECK(game_key == 0 && cvars["bxt_camera"] == "0" && drawn("Show picture") && !drawn("Search"));
	key('h');
	CHECK(cvars["bxt_camera"] == "1" && drawn("Hide picture"));
	key('d');
	CHECK(game_key == 'd');
	key('y');
	CHECK(game_key == 'y');
	// This needs the menu.
	key('n');
	CHECK(drawn("Add this preset") && drawn("Freecam"));
	key(K_ESCAPE);
	CHECK(!drawn("Add this preset") && drawn("Freecam"));

	// With a key for the pointer, the game has the mouse and the keys until the player holds it.
	const int POINTER = K_MOUSE1 + 2;
	const auto turns_player = [&] {
		const float yaw = fake.angles[1];
		point(100, 0);
		return std::exchange(fake.angles[1], yaw) != yaw;
	};
	cvars["bxt_camera_menu_keys"] = "pointer=MOUSE3 scroll=ALT";
	key('h');
	CHECK(game_key == 'h' && cvars["bxt_camera"] == "1");
	key(K_MOUSE1);
	CHECK(game_key == K_MOUSE1 && turns_player());
	key(POINTER, 1);
	CHECK(game_key == 0);
	key('h');
	CHECK(game_key == 0 && cvars["bxt_camera"] == "0");
	key('h');
	for (const int walks : { 'w', 'd' }) {
		key(walks);
		CHECK(game_key == walks);
	}
	const float yaw = fake.angles[1];
	point(-10, 0);
	CHECK(fake.angles[1] == yaw && cmd.viewangles[1] == yaw);
	// To the lowest row, where the button for the HUD is the first one, because there is no other camera to go to.
	point(-2000, 2000);
	point(200, -20);
	key(K_MOUSE1);
	CHECK(game_key == 0 && cvars["bxt_camera_hide_hud"] == "1" && !drawn("Freecam"));
	// The mouse is for the game again while they can't be seen, but the key brings them back.
	CHECK(turns_player());
	key('u');
	CHECK(cvars["bxt_camera_hide_hud"] == "0" && drawn("Freecam"));
	key(POINTER, 0);
	// While the HUD is hidden, holding the key for the pointer shows everything, and a click on the button shows it for good.
	key('u');
	CHECK(cvars["bxt_camera_hide_hud"] == "0"); // That key is for the game now.
	cvars["bxt_camera_hide_hud"] = "1";
	CHECK(!drawn("Freecam") && GameHudHidden() && turns_player());
	key(POINTER, 1);
	CHECK(drawn("Freecam") && drawn("Show HUD") && !GameHudHidden() && !turns_player());
	key(POINTER, 0);
	CHECK(!drawn("Freecam") && GameHudHidden() && cvars["bxt_camera_hide_hud"] == "1");
	key(POINTER, 1);
	key('u');
	CHECK(cvars["bxt_camera_hide_hud"] == "0" && drawn("Freecam"));
	key('u');
	CHECK(cvars["bxt_camera_hide_hud"] == "1" && !drawn("Freecam") && GameHudHidden());
	key('u');
	CHECK(cvars["bxt_camera_hide_hud"] == "0" && drawn("Freecam"));
	// The game can miss that the mouse button is up, such as while a demo loads. The next click still counts.
	Command("bxt_camera_menu");
	CHECK(drawn("Search"));
	point(-2000, -2000);
	key(K_MOUSE1, 1);
	Command("bxt_camera_menu");
	CHECK(!drawn("Search"));
	point(-2000, 2000);
	point(200, -20);
	drawn("");
	key(K_MOUSE1);
	CHECK(cvars["bxt_camera_hide_hud"] == "1");
	fake.console.clear();
	Command("bxt_camera_status");
	CHECK(Printed("Last click: the pinned buttons, hud"));
	key('u');
	CHECK(cvars["bxt_camera_hide_hud"] == "0" && drawn("Freecam"));
	// The same if the click before that was for the open menu, or for the buttons.
	const auto clicks_hud = [&](int times) {
		for (int i = 0; i < times; ++i) {
			const auto old = cvars["bxt_camera_hide_hud"];
			key(K_MOUSE1);
			if (cvars["bxt_camera_hide_hud"] == old)
				return false;
			key('u');
			drawn("");
		}
		return true;
	};
	Command("bxt_camera_menu");
	drawn("");
	point(-2000, -2000);
	key(K_MOUSE1, 1);
	Command("bxt_camera_menu");
	drawn("");
	point(-2000, 2000);
	point(200, -20);
	CHECK(clicks_hud(3));
	key(K_MOUSE1, 1);
	key('u');
	drawn("");
	CHECK(clicks_hud(3));
	// In a demo, the engine only gives keys to the game if it doesn't know about the demo. The buttons still have to.
	const auto old_own_menus = std::exchange(cvars["bxt_camera_own_menus"], "Mine=1,0,0,1,demo_pause");
	const bool turned_before = std::exchange(game_turns, false);
	demo_playing = 1;
	drawn("");
	point(-2000, -2000);
	point(20, 45);
	CHECK(drawn("Pause") && !drawn("Resume"));
	key(K_MOUSE1);
	CHECK(drawn("Resume") && demo_playing == 1);
	fake.console.clear();
	Command("bxt_camera_status");
	CHECK(Printed("Last click: the pinned buttons, demo_pause") && !Printed("nothing to do now"));
	key(K_MOUSE1);
	CHECK(!drawn("Resume"));
	key(K_SPACE);
	CHECK(drawn("Resume") && game_key != K_SPACE);
	key(K_SPACE);
	CHECK(!drawn("Resume"));
	demo_playing = 0;
	// A key to hold for turning the camera instead of moving the pointer.
	cvars["bxt_camera_menu_keys"] = "hold_turn=MOUSE4 pointer=MOUSE3 scroll=ALT";
	const int TURN = K_MOUSE1 + 3;
	for (const bool demo : { false, true }) {
		demo_playing = demo;
		Command("bxt_camera_add", { "turned" });
		const auto angles = [] { return CameraAngles(); };
		drawn("");
		const auto before = angles();
		point(10, 0);
		drawn("");
		CHECK(angles().y == before.y);
		key(TURN, 1);
		point(10, 5);
		drawn("");
		const auto after = angles();
		CHECK(after.y != before.y && after.x != before.x);
		key(TURN, 0);
		point(10, 0);
		drawn("");
		CHECK(angles().y == after.y);
		Command("bxt_camera_lock");
		key(TURN, 1);
		point(10, 0);
		CHECK(drawn("This camera is locked."));
		CHECK(angles().y == after.y);
		key(TURN, 0);
		Command("bxt_camera_lock");
		// One that moves behind the player keeps the new angle.
		Command("bxt_camera_follow", { "player", "behind" });
		drawn("");
		const auto side = cvars["bxt_camera_follow_side"];
		key(TURN, 1);
		drawn("");
		point(100, 0);
		drawn("");
		CHECK(cvars["bxt_camera_follow_side"] != side);
		key(TURN, 0);
		const auto kept = cvars["bxt_camera_follow_side"];
		point(100, 0);
		drawn("");
		CHECK(cvars["bxt_camera_follow_side"] == kept);
		Command("bxt_camera_follow", { "player" });
		key(TURN, 1);
		CHECK(drawn("This camera turns by itself"));
		key(TURN, 0);
		Command("bxt_camera_remove");
	}
	cvars["bxt_camera_menu_keys"] = "pointer=MOUSE3 scroll=ALT";
	demo_playing = 0;
	game_turns = turned_before;
	cvars["bxt_camera_own_menus"] = old_own_menus;
	drawn("");
	key(POINTER, 0);
	CHECK(turns_player());

	// The same while the menu is open.
	cvars["bxt_camera_buttons_position"] = "";
	Command("bxt_camera_menu");
	key('h');
	CHECK(game_key == 'h' && cvars["bxt_camera"] == "1" && drawn("Search") && IsSelected("Cameras") && drawn("Hold MOUSE3 to use the menu. A right click") && turns_player());
	for (const int other : { K_MOUSE1, K_ESCAPE, K_DOWNARROW, K_MWHEELUP }) {
		key(other);
		CHECK(game_key == other && drawn("Search") && IsSelected("Cameras"));
	}
	key(POINTER, 1);
	CHECK(game_key == 0 && !drawn("Hold MOUSE3 to use the menu. A right click") && !turns_player());
	key('h');
	CHECK(game_key == 0 && cvars["bxt_camera"] == "0");
	key('h');
	key(K_DOWNARROW);
	CHECK(game_key == 0);
	// These aren't on a button, or the player walks with them.
	for (const int other : { 'y', 'w', 'd' }) {
		key(other);
		CHECK(game_key == other);
	}
	// Flying doesn't need to close it, and works while the pointer is there.
	key('f');
	CHECK(drawn("Search") && IsSelected("Cameras") && drawn("Stop freecam") && drawn("Freecam"));
	const auto flown = [&] {
		const float before = drawn_origins.at(1);
		keys.forwardmove = 400;
		for (int i = 0; i < 20; ++i)
			point(0, 0);
		keys.forwardmove = 0;
		drawn_origins.clear();
		DrawFrame();
		return cmd.forwardmove == 0 && std::abs(drawn_origins.at(1) - before) > 1;
	};
	drawn_origins.clear();
	DrawFrame();
	CHECK(flown());
	key(POINTER, 0);
	CHECK(flown());
	key(POINTER, 1);
	key('f');
	CHECK(!drawn("Stop freecam") && drawn("Freecam"));
	// A name can have every letter, also after letting go of the key.
	key('r');
	key(POINTER, 0);
	for (int i = 0; i < 40; ++i)
		key(K_BACKSPACE);
	key('w');
	key('h');
	CHECK(game_key == 0 && drawn("wh_"));
	key(K_ENTER);
	CHECK(drawn("Search") && IsSelected("Cameras") && IsSelected("wh"));
	key('h');
	CHECK(game_key == 'h');
	// Opening the console doesn't close it, and loading a map doesn't either.
	console_open = true;
	key('p');
	CHECK(drawn("Search") && IsSelected("Cameras"));
	console_open = false;
	Detour<void __cdecl()>("client:HUD_VidInit")();
	key('y');
	CHECK(drawn("Search") && IsSelected("Cameras"));
	key(POINTER, 1);
	key(K_ESCAPE);
	key(POINTER, 0);
	CHECK(!drawn("Search"));

	// Holding Esc removes a key, and the game doesn't get the held key after that.
	Command("bxt_camera_options_menu");
	key(POINTER, 1);
	for (int i = 0; i < 10; ++i)
		key(K_PGDN);
	for (int i = 0; i < 70; ++i)
		key(K_UPARROW);
	for (int i = 0; i < 22; ++i)
		key(K_DOWNARROW);
	key(K_ENTER);
	key(POINTER, 0);
	CHECK(drawn("Press a key"));
	for (int i = 0; i < 40; ++i) {
		key(K_ESCAPE, 1);
		drawn("");
		std::this_thread::sleep_for(std::chrono::milliseconds(30));
		CHECK(game_key == 0);
	}
	CHECK(drawn("has no keybind now.") && drawn("Search"));
	key(K_ESCAPE, 0);
	key(K_ESCAPE, 1);
	CHECK(game_key == K_ESCAPE);
	key(K_ESCAPE, 0);
	cvars["bxt_camera_menu_keys"] = "pointer=MOUSE3 scroll=ALT";
	Command("bxt_camera_menu");
	Command("bxt_camera_menu");

	// A right click keeps the pointer, until its key or Esc.
	Command("bxt_camera_menu");
	for (const int ends : { POINTER, static_cast<int>(K_ESCAPE) }) {
		key(K_MOUSE1 + 1);
		CHECK(game_key == K_MOUSE1 + 1);
		key(POINTER, 1);
		point(-2000, -2000);
		key(K_MOUSE1 + 1);
		CHECK(game_key == 0);
		key(POINTER, 0);
		CHECK(!turns_player());
		key(K_MOUSE1 + 1);
		key('h');
		key('h');
		CHECK(game_key == 0 && !turns_player());
		key('w');
		CHECK(game_key == 'w');
		key(ends);
		CHECK(turns_player() && drawn("Search"));
	}
	// On a pinned menu, the right click opens the dropdown menu, which goes away with the pointer.
	Command("bxt_camera_menu");
	const bool turned_too = std::exchange(game_turns, false);
	cvars["bxt_camera_own_menus"] = "mine=1,0,0,1,lock,hud";
	key(POINTER, 1);
	drawn("");
	point(-2000, -2000);
	point(20, 45);
	key(K_MOUSE1 + 1);
	CHECK(game_key == 0 && drawn("Remove \"Lock camera\"") && drawn("Hide this menu"));
	key(POINTER, 0);
	CHECK(turns_player() && !drawn("Remove \"Lock camera\"") && drawn("Lock camera"));
	key(POINTER, 1);
	point(-2000, -2000);
	point(20, 45);
	key(K_MOUSE1 + 1);
	CHECK(drawn("Add a button"));
	point(5, 2 + 24 + 5);
	key(K_MOUSE1);
	CHECK(cvars["bxt_camera_own_menus"].find(",hud") != std::string::npos && cvars["bxt_camera_own_menus"].find("lock") == std::string::npos && drawn("Removed \"Lock camera\""));
	cvars["bxt_camera_own_menus"] = "";
	// Renaming a demo of the small menu opens the whole one until that's done.
	const std::filesystem::path demos = "demos for the tests";
	std::filesystem::create_directories(demos);
	WriteDemo(demos / "a.dem", true);
	cvars["bxt_camera_demos_position"] = "0 0";
	key(POINTER, 0);
	drawn("");
	std::this_thread::sleep_for(std::chrono::milliseconds(600));
	key(POINTER, 1);
	CHECK(drawn("|a|") || drawn("a"));
	point(-2000, -2000);
	point(20, 45);
	key(K_MOUSE1 + 1);
	CHECK(drawn("Delete") && !drawn("Search"));
	point(5, 2 + 24 * 3 + 5);
	key(K_MOUSE1);
	CHECK(drawn("Search") && drawn("a_"));
	key('b');
	key(K_ENTER);
	CHECK(!drawn("Search") && std::filesystem::exists(demos / "ab.dem") && !std::filesystem::exists(demos / "a.dem"));
	std::filesystem::remove_all(demos);
	cvars["bxt_camera_demos_position"] = "";
	key(POINTER, 0);
	game_turns = turned_too;
	Command("bxt_camera_menu");
	CHECK(drawn("Search"));
	// The pointer also works while the player types.
	key(POINTER, 1);
	key('i');
	key(POINTER, 0);
	CHECK(turns_player());
	key(POINTER, 1);
	CHECK(!turns_player());
	key('w');
	CHECK(game_key == 0 && drawn("w_"));
	key(K_ESCAPE);
	key(POINTER, 0);
	CHECK(drawn("Search") && !drawn("w_"));
	Command("bxt_camera_menu");

	// With detached buttons, the keys for the menu only change their tab without the pointer.
	cvars["bxt_camera_buttons_position"] = "0.5 1";
	Command("bxt_camera_path_menu");
	key('y');
	CHECK(!drawn("Search") && IsSelected("Campath") && drawn("New point"));
	Command("bxt_camera_menu");
	key('y');
	CHECK(!drawn("Search") && IsSelected("Cameras"));
	Command("bxt_camera_options_menu");
	key('y');
	CHECK(drawn("Search") && IsSelected("Options"));
	Command("bxt_camera_options_menu");
	key(POINTER, 1);
	Command("bxt_camera_demo_menu");
	key('y');
	CHECK(drawn("Search") && IsSelected("Demos"));
	Command("bxt_camera_demo_menu");
	key('y');
	CHECK(!drawn("Search") && IsSelected("Cameras"));
	// It stays there too, but not after the buttons are gone.
	key(K_MOUSE1 + 1);
	key(POINTER, 0);
	CHECK(!turns_player());
	key('u');
	fake.events[BXT_EVENT_FRAME](nullptr, nullptr, nullptr);
	key('u');
	CHECK(turns_player() && !drawn("Freecam"));
	key(POINTER, 1);
	key('u');
	key(POINTER, 0);
	CHECK(turns_player() && drawn("Freecam"));
	// The last one opens again, also instead of changing the tab of the buttons, and the same command closes it.
	Command("bxt_camera_options_menu");
	Command("bxt_camera_options_menu");
	Command("bxt_camera_path_menu");
	Command("bxt_camera_last_menu");
	key('y');
	CHECK(drawn("Search") && IsSelected("Options"));
	Command("bxt_camera_last_menu");
	key('y');
	CHECK(!drawn("Search") && drawn("Freecam"));
	Command("bxt_camera_menu");
	cvars["bxt_camera_buttons_position"] = "";
	// With only the controls on the screen, there are no tabs to change.
	cvars["bxt_camera_buttons_layout"] = "1";
	cvars["bxt_camera_controls_position"] = "0.5 1";
	key('y');
	CHECK(drawn("Freecam") && !drawn("New camera"));
	Command("bxt_camera_menu");
	key('y');
	CHECK(drawn("Search") && drawn("New camera"));
	Command("bxt_camera_menu");
	// The layouts are in the options.
	cvars["bxt_camera_menu_keys"] = "pointer=NONE scroll=ALT";
	Command("bxt_camera_options_menu");
	GoToName(key, selected, "    Pinned buttons", K_PGUP, K_PGDN);
	CHECK(drawn("Groups that snap") && drawn("- Menu"));
	GoToName(key, selected, "Layout");
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_buttons_layout"] == "0" && drawn("One block") && !cvars["bxt_camera_buttons_position"].empty());
	key(K_RIGHTARROW);
	CHECK(cvars["bxt_camera_buttons_layout"] == "1" && drawn("Groups that snap") && drawn("Tab, in a row"));
	// Older versions had more of them.
	cvars["bxt_camera_buttons_layout"] = "3";
	CHECK(drawn("Groups that snap"));
	GoToName(key, selected, "Order of buttons");
	key(K_RIGHTARROW);
	CHECK(drawn("Drag the buttons into the order") && drawn("Done") && IsSelected("Cameras"));
	key(K_ESCAPE);
	CHECK(!drawn("Done") && drawn("Search"));
	key(K_ESCAPE);
	cvars["bxt_camera_buttons_position"] = cvars["bxt_camera_controls_position"] = "";
	Command("bxt_camera_menu");
	Command("bxt_camera_menu");

	cvars["bxt_camera_menu_keys"] = "pointer=NONE scroll=ALT";
	key('h');
	CHECK(game_key == 'h' && !drawn("Freecam"));
	RemoveCameras();
	std::filesystem::remove(file);
}

// How the plugin starts ffmpeg. camera_video.cpp makes videos with it.
static void TestFfmpeg()
{
	using Kind = VideoFormat::Encoder;
	CHECK(FfmpegEncoders(Kind::AUTO).size() == 4 && FfmpegEncoders(Kind::GPU).size() == 3);
	CHECK(FfmpegEncoders(Kind::NVENC).size() == 1 && FfmpegEncoders(Kind::CPU).size() == 1);

	VideoFormat format;
	format.width = 640;
	format.height = 360;
	const auto text = [&](Kind kind) {
		std::string all;
		for (const auto& one : FfmpegArguments(format, FfmpegEncoders(kind)[0], "a b.mp4"))
			all += one + "|";
		return all;
	};
	const auto has = [&](Kind kind, const char* part) { return text(kind).find(part) != std::string::npos; };
	CHECK(has(Kind::AUTO, "|-c:v|h264_nvenc|") && has(Kind::AUTO, "|-b:v|20000000|") && !has(Kind::AUTO, "aac") && has(Kind::AUTO, "|-y|a b.mp4|"));
	format.sound_rate = 44100;
	format.h265 = true;
	format.quality = 100;
	CHECK(has(Kind::NVENC, "|-c:v|hevc_nvenc|") && has(Kind::NVENC, "|-cq|12|") && has(Kind::NVENC, "|aac|") && has(Kind::NVENC, "|hvc1|"));
	CHECK(has(Kind::CPU, "|-c:v|libx265|") && has(Kind::CPU, "|-crf|12|"));

	// The size of everything after its number and size, which is only unknown for the whole video.
	const auto start = VideoStart(format);
	CHECK(start.size() > 100 && start[0] == 0x1A && start[1] == 0x45);
	const auto part = VideoPart(VideoTrack::SOUND, 1.5, 1000);
	const auto size = [&](size_t at) { return part[at + 6] << 8 | part[at + 7]; };
	CHECK(part[4] == 1 && size(4) == static_cast<int>(part.size() - 12 + 1000));
	CHECK(part[12] == 0xE7 && part[29] == 0xA3 && size(30) == 1004 && part[38] == 0x82);

	CHECK(FfmpegError("[h264_nvenc @ 000001] [x @ 2] Too old.\r\n\r\n[a @ 3] Too old\nUpdate it.\nMore\n") == "Too old, Update it");
	CHECK(FfmpegError("") == "" && FfmpegError("[") == "[");
}

static void TestUsage(const std::filesystem::path& folder)
{
	const auto data = folder / "usage-data.txt", report = folder / "usage.txt";
	std::filesystem::remove(data);
	const auto frame = [] { fake.events[BXT_EVENT_FRAME](nullptr, "", nullptr); };
	const auto key = [](int key) {
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 1);
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, 0);
	};
	const auto text = [&] {
		Command("bxt_camera_usage_report");
		std::ifstream file(report);
		return std::string{ std::istreambuf_iterator<char>(file), {} };
	};
	const auto has = [](const std::string& all, const std::string& part) { return all.find(part) != std::string::npos; };

	// Nothing is counted while it's off.
	Command("bxt_camera_add", { "usage 1" });
	Command("bxt_camera_add", { "usage 2" });
	frame();
	auto all = text();
	CHECK(has(all, "\n0 of ") && !has(all, "bxt_camera_add  ("));

	fake.cvars["bxt_camera_usage"] = "1";
	frame();
	fake.cvars["bxt_camera_follow_distance"] = "333";
	frame();
	Command("bxt_camera_next");
	Command("bxt_camera_next");
	frame();
	all = text();
	CHECK(has(all, "      2  bxt_camera_next  (bind or config file: 2)") && has(all, "      1  bxt_camera_follow_distance  (the console, a bind"));
	CHECK(has(all, "\"333\"  by the console, a bind, a config file or another plugin"));
	// Selecting another camera shows its values, but the player changed nothing.
	CHECK(!has(all, "by bxt_camera_next"));

	const std::string old = fake.cvars["bxt_camera_hide_hud"];
	Command("bxt_camera_hud");
	CHECK(has(text(), "bxt_camera_hide_hud  \"0\" -> \"1\"  by bxt_camera_hud"));
	Command("bxt_camera_hud");
	CHECK(fake.cvars["bxt_camera_hide_hud"] == old);

	// A button of the menu by its key, and a setting with the keys.
	Command("bxt_camera_menu");
	DrawFrame();
	key('k');
	key('k');
	key('u');
	key('u');
	all = text();
	CHECK(has(all, "      2  Lock camera  (key: 2)") && has(all, "      2  bxt_camera_lock  (menu: 2)"));
	CHECK(has(all, "bxt_camera_hide_hud  \"0\" -> \"1\"  by the menu with the key U"));
	CHECK(has(all, "Never used:") && has(all, "         Load\n") && has(all, "         bxt_camera_path_clear\n"));
	key(K_ESCAPE);

	// The file has everything for the next start.
	std::ifstream saved(data);
	const std::string lines{ std::istreambuf_iterator<char>(saved), {} };
	// Windows doesn't replace or remove open files.
	saved.close();
	CHECK(has(lines, "button\tLock camera\tkey\t2\n") && has(lines, "starts\t") && has(lines, "change\t"));
	Command("bxt_camera_usage_reset");
	CHECK(!has(text(), "Lock camera  ("));
	fake.cvars["bxt_camera_usage"] = "0";
	frame();
	Command("bxt_camera_remove");
	Command("bxt_camera_remove");
	std::filesystem::remove(data);
	std::filesystem::remove(report);
}

namespace camera
{
	extern const bxt_api* api;
	bool MenuOpen();
	namespace control { extern bool enabled; }
}

// The player hides the plugin or turns off the keybinds of all plugins, with the commands of Bunnymod XT.
static void TestToggles()
{
	static bool hidden, keys_off;
	hidden = keys_off = false;
	const auto old_api = camera::api;
	static bxt_api api;
	api = *old_api;
	api.version = 9;
	api.hud_hidden = [](bxt_plugin*) { return static_cast<int>(hidden); };
	api.keys_off = [](bxt_plugin*) { return static_cast<int>(keys_off); };
	camera::api = &api;
	const auto cvars = fake.cvars;
	const auto frame = [] {
		fake.events[BXT_EVENT_FRAME](nullptr, "", nullptr);
		fake.drawn.clear(); fake.selected.clear();
		return DrawFrame();
	};
	const auto press = [](int key, int down) {
		game_key = 0;
		Detour<void __cdecl(int, int)>("engine:Key_Event")(key, down);
		return game_key == key;
	};
	const auto drawn = [](const char* text) { return fake.drawn.find(text) != std::string::npos; };
	params.nextView = 0;

	Command("bxt_camera_place");
	frame();
	CHECK(frame() == 3);
	Command("bxt_camera_menu");
	frame();
	CHECK(MenuOpen() && drawn("Options"));
	CHECK(!press('z', 1));

	// The menu closes, and the picture goes away.
	hidden = true;
	frame();
	CHECK(!MenuOpen() && frame() == 1 && !drawn("Options"));
	press('z', 0);
	CHECK(press('z', 1));
	press('z', 0);
	fake.console.clear();
	Command("bxt_camera_menu");
	CHECK(!MenuOpen() && Printed("bxt_plugins_hud camera 1"));
	// The camera's view on the whole screen stays.
	Command("bxt_camera_switch");
	frame();
	CHECK(frame() == 3);
	Command("bxt_camera_switch");
	hidden = false;
	frame();
	CHECK(frame() == 3);

	// Without keybinds.
	Command("bxt_camera_menu");
	frame();
	CHECK(MenuOpen() && !press('z', 1));
	keys_off = true;
	frame();
	CHECK(!MenuOpen());
	press('z', 0);
	CHECK(press('z', 1));
	press('z', 0);
	fake.console.clear();
	Command("bxt_camera_menu");
	CHECK(!MenuOpen() && Printed("bxt_plugins_keys 1"));
	CHECK(frame() == 3);
	// The player can move again.
	keys_off = false;
	Command("bxt_camera_control");
	frame();
	CHECK(control::enabled);
	keys_off = true;
	frame();
	CHECK(!control::enabled);
	// In a demo, keys still get to the game without opening its menu.
	demo_playing = 1;
	CHECK(press('z', 1));
	press('z', 0);
	demo_playing = 0;
	keys_off = false;
	Command("bxt_camera_remove");
	frame();
	fake.cvars = cvars;
	camera::api = old_api;
}

// Shows how many checks each part had, so that a part that didn't run is noticed.
template<typename Part>
static void Run(const char* name, Part part)
{
	const int before = checks;
	part();
	std::cout << name << ": " << checks - before << std::endl;
}

int main(int, char** argv)
{
	std::filesystem::remove_all(std::filesystem::absolute(argv[0]).parent_path() / "saves");
	Run("TestFfmpeg", [&] { TestFfmpeg(); });
	Run("TestCameraViews", [&] { TestCameraViews(); });
	Run("TestDemoEverything", [&] { TestDemoEverything(); });
	Run("TestPlugin", [&] { TestPlugin(); });
	Run("TestZoom", [&] { TestZoom(); });
	Run("TestControl", [&] { TestControl(); });
	Run("TestDrawnPlace", [&] { TestDrawnPlace(); });
	Run("TestControlInGrid", [&] { TestControlInGrid(); });
	Run("TestCameras", [&] { TestCameras(); });
	Run("TestFollow", [&] { TestFollow(); });
	Run("TestFollowPresets", [&] { TestFollowPresets(); });
	Run("TestDemo", [&] { TestDemo(); });
	Run("TestRecordingDemos", [&] { TestRecordingDemos(); });
	Run("TestClicks", [&] { TestClicks(); });
	Run("TestKeysInDemos", [&] { TestKeysInDemos(); });
	Run("TestClockFinder", [&] { TestClockFinder(); });
	Run("TestTimes", [&] { TestTimes(); });
	Run("TestPlayback", [&] { TestPlayback(); });
	Run("TestLists", [&] { TestLists(); });
	Run("TestMenu", [&] { TestMenu(); });
	Run("TestSharedLook", [&] { TestSharedLook(); });
	Run("TestFreecam", [&] { TestFreecam(); });
	Run("TestFirstMenus", [&] { TestFirstMenus(); });
	Run("TestUndo", [&] { TestUndo(); });
	Run("TestGuideInGame", [&] { TestGuideInGame(); });
	Run("TestVideo", [&] { TestVideo(); });
	Run("TestSound", [&] { TestSound(); });
	Run("TestGameSounds", [&] { TestGameSounds(); });
	Run("TestRecording", [&] { TestRecording(std::filesystem::absolute(argv[0]).parent_path()); });
	Run("TestAuto", [&] { TestAuto(); });
	Run("TestPathPoints", [&] { TestPathPoints(); });
	Run("TestPath", [&] { TestPath(std::filesystem::absolute(argv[0]).parent_path() / "cameras.txt"); });
	Run("TestDemoPath", [&] { TestDemoPath(); });
	Run("TestSaved", [&] { TestSaved(); });
	Run("TestSavesTab", [&] { TestSavesTab(); });
	Run("TestSaveFiles", [&] { TestSaveFiles(std::filesystem::absolute(argv[0]).parent_path() / "files for saves"); });
	Run("TestCameraLines", [&] { TestCameraLines(std::filesystem::absolute(argv[0]).parent_path() / "lines.txt"); });
	Run("TestBelongs", [&] { TestBelongs(); });
	Run("TestKinds", [&] { TestKinds(std::filesystem::absolute(argv[0]).parent_path() / "kinds.txt"); });
	Run("TestUsage", [&] { TestUsage(std::filesystem::absolute(argv[0]).parent_path()); });
	Run("TestToggles", [&] { TestToggles(); });
	std::cout << checks - failures << " of " << checks << " checks passed\n";
	return failures != 0;
}
