#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <bxt_plugin.h>
#include <hlsdk.hpp>

#include "camera.hpp"
#include "camera_fakes.hpp"
#include "recording.hpp"
#include "saved.hpp"

#include <GL/gl.h>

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
extern "C" {
	void APIENTRY glGetIntegerv(GLenum, GLint* v) { v[0] = v[1] = 0; v[2] = 640; v[3] = 480; }
	void APIENTRY glGetFloatv(GLenum, GLfloat*) {}
	void APIENTRY glClearColor(GLclampf, GLclampf, GLclampf, GLclampf) {}
	void APIENTRY glClear(GLbitfield) {}
	void APIENTRY glEnable(GLenum) { gl_scissor = true; }
	void APIENTRY glDisable(GLenum) { gl_scissor = false; }
	void APIENTRY glScissor(GLint, GLint, GLsizei, GLsizei) {}
}

// A game and a Bunnymod XT without anything in them.
struct Fake
{
	std::string console;
	std::map<std::string, std::string> cvars;
	std::map<std::string, bxt_command_fn> commands;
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
	std::string drawn;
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
	fake.commands.at(name)(nullptr, count, args.data(), nullptr);
}

static bool Printed(const char* text)
{
	return fake.console.find(text) != std::string::npos;
}

// What the engine's functions do.
static int weapons, particles, triangles, frustums, seen_effects;
static float seen_fov;
static unsigned char player_pvs[4];

static void __cdecl GameCalcRefdef(ref_params_t* params) { params->vieworg[0] = 11; params->viewangles[1] = 22; params->viewangles[2] = 3; }
static int __cdecl GameZero() { return 0; }
static void __cdecl GameNothing() {}
static void __cdecl GameRedraw(float, int) {}
static void __cdecl GameFrame(double) {}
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

static ref_params_t params;

// Turns by 5 degrees each time, and the player holds the keys below.
static usercmd_t keys;
static void __cdecl GameCreateMove(float, usercmd_t* cmd, int active)
{
	if (active)
		fake.angles[1] += 5;
	*cmd = keys;
	for (int i = 0; i < 3; ++i)
		cmd->viewangles[i] = fake.angles[i];
}

static void GameMessageBegin(int destination, int, const float*, edict_t*) { fake.destination = destination; }

static bxt_api MakeApi()
{
	bxt_api api{};
	api.version = 3;
	api.print = [](bxt_plugin*, const char* text) { fake.console += text; };
	api.on = [](bxt_plugin*, bxt_event event, bxt_event_fn function, void*) { fake.events[event] = function; };
	api.command = [](bxt_plugin*, const char* name, bxt_command_fn function, void*) { fake.commands[name] = function; return 1; };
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
	api.draw_text = [](bxt_plugin*, int x, int, const char* text, const float*) { fake.drawn += text; return x; };
	api.screen = [](bxt_plugin*, bxt_screen* out) { *out = { 640, 480, 16 }; };
	api.get_interface = [](bxt_plugin*, const char* name_) -> void* {
		const std::string name(name_);
		if (name == "cl_enginefuncs") return &fake.client;
		if (name == "enginefuncs") return &fake.server;
		if (name == "globals") return &fake.globals;
		if (name == "edicts") return fake.edicts.data();
		if (name == "player") return &fake.edicts[1];
		if (name == "engine:scr_fov_value") return &fake.fov;
		return nullptr;
	};
	// The parameters are the only thing in the engine here.
	api.module = [](bxt_plugin*, const char*, size_t* size) -> void* {
		*size = sizeof(ref_params_t);
		return &params;
	};
	api.symbol = [](bxt_plugin*, const char*, const char* name) -> void* {
		if (std::string(name) == "HUD_TempEntUpdate") return reinterpret_cast<void*>(GameEffects);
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
	api.hook_bxt = [](bxt_plugin*, const char* name, void* detour, void** next) {
		fake.detours[name] = detour;
		*next = fake.functions[name];
		return 1;
	};
	api.game_function = [](bxt_plugin*, const char* name) { return fake.functions[name]; };
	return api;
}

// Draws a frame like the engine, and returns how many views it had.
static int DrawFrame(bool hud = true)
{
	Detour<void __cdecl(double)>("client:HUD_Frame")(0);
	fake.visible.clear();
	params.viewport[0] = params.viewport[1] = 0;
	params.viewport[2] = 640;
	params.viewport[3] = 480;
	int views = 0;
	do {
		Detour<void __cdecl(ref_params_t*)>("client:V_CalcRefdef")(&params);
		if (!params.onlyClientDraw) {
			Detour<void __cdecl()>("engine:R_SetFrustum")();
			Detour<void __cdecl()>("engine:R_DrawViewModel")();
			Detour<void __cdecl()>("engine:R_DrawParticles")();
		}
		Detour<void __cdecl()>("client:HUD_DrawTransparentTriangles")();
		Detour<int __cdecl()>("engine:V_FadeAlpha")();
		++views;
	} while (params.nextView && views < 10);
	if (hud) {
		Detour<void __cdecl(float, int)>("client:HUD_Redraw")(0, 0);
		fake.events[BXT_EVENT_HUD](nullptr, "", nullptr);
	}
	fake.events[BXT_EVENT_FRAME](nullptr, "", nullptr);
	return views;
}

static void TestPlugin()
{
	const auto add = [](const char* name, auto function) { fake.functions[name] = reinterpret_cast<void*>(function); };
	add("client:V_CalcRefdef", GameCalcRefdef);
	add("client:CL_IsThirdPerson", GameZero);
	add("client:HUD_Init", GameNothing);
	add("client:HUD_VidInit", GameNothing);
	add("client:HUD_Redraw", GameRedraw);
	add("client:HUD_Frame", GameFrame);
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
	fake.demo.IsPlayingback = [] { return 0; };
	fake.demo.IsRecording = [] { return static_cast<int>(fake.recording_demo); };
	fake.server.pfnMessageBegin = GameMessageBegin;
	fake.client.pDemoAPI = &fake.demo;
	fake.globals.maxEntities = 20;
	fake.server.pfnSetFatPVS = [](float*) { std::fill(player_pvs, player_pvs + 4, static_cast<unsigned char>(0xff)); return player_pvs; };
	fake.server.pfnCheckVisibility = [](const edict_t*, unsigned char*) { return 1; };

	auto old = MakeApi();
	old.version = 2;
	CHECK(!bxt_plugin_main(&old, nullptr) && Printed("needs a newer version"));
	static const auto api = MakeApi();
	CHECK(bxt_plugin_main(&api, nullptr));
	CHECK(fake.detours.size() == 14);

	// Nothing changes without a camera.
	CHECK(DrawFrame() == 1 && weapons == 1 && particles == 1 && triangles == 1 && seen_fov == 90);
	CHECK(fake.hook_count == 2);
	Detour<void __cdecl()>("client:HUD_Init")();
	CHECK(fake.hook_count == 4 && fake.hooks.size() == 2);
	DrawFrame();
	CHECK(fake.hook_count == 4);

	// A game that doesn't have everything.
	const auto frustum = std::exchange(fake.functions["engine:R_SetFrustum"], nullptr);
	fake.cvars["bxt_camera_fov"] = "45";
	Command("bxt_camera_place");
	CHECK(Printed("engine:R_SetFrustum wasn't found in this game, so bxt_camera_fov doesn't work."));
	CHECK(!Printed("couldn't be hooked"));
	fake.functions["engine:R_SetFrustum"] = frustum;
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

static void TestSaved(const std::filesystem::path& file)
{
	std::filesystem::remove(file);
	Command("bxt_camera_set", { "-1.5", "2", "3", "4", "5" });
	fake.cvars["bxt_camera_fov"] = "45";
	Command("bxt_camera_save", { "big", "door" });
	CHECK(Printed("Saved the camera \"big door\" for c1a0."));
	fake.console.clear();
	Command("bxt_camera_save");
	Command("bxt_camera_save", { "a\"b" });
	CHECK(Printed("Usage: bxt_camera_save"));

	// Lines that the player added stay.
	std::ofstream(file, std::ios::app) << "my notes\nc1a1 lab 1 2 3 4 5 60\nc1a0 broken 1 2\n";
	fake.cvars["bxt_camera_fov"] = "90";
	Command("bxt_camera_set", { "0", "0", "0", "0", "0" });
	fake.console.clear();
	Command("bxt_camera_load", { "Big Door" });
	CHECK(Printed("bxt_camera_set -1.50 2.00 3.00 4.00 5.00") && fake.cvars["bxt_camera_fov"] == "45");

	fake.console.clear();
	Command("bxt_camera_load", { "lab" });
	CHECK(Printed("is for another map: c1a1.") && Printed("Saved cameras for c1a0: big door\n"));
	Command("bxt_camera_load", { "nope" });
	CHECK(Printed("There's no saved camera with the name \"nope\"."));
	Command("bxt_camera_load");
	CHECK(Printed("Usage: bxt_camera_load"));

	// The same name again replaces it.
	Command("bxt_camera_set", { "9", "9", "9", "0", "0" });
	Command("bxt_camera_save", { "big door" });
	const auto all = SavedCameras(file).All();
	CHECK(all.size() == 2 && all[0].values[0] == 9 && all[1].name == "lab" && all[1].values[5] == 60);
	std::ifstream stream(file);
	const std::string text((std::istreambuf_iterator<char>(stream)), {});
	CHECK(text.find("my notes") != std::string::npos && text.find("c1a0 broken 1 2") != std::string::npos);
	stream.close();
	std::filesystem::remove(file);

	CHECK(!SavedCameras(file.parent_path() / "no such folder" / "cameras.txt").Save(all[0]));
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

	// At 120 frames in a second, every second one is for the video.
	params.frametime = 1.0f / 120;
	fake.console.clear();
	Command("bxt_camera_record", { "test" });
	CHECK(Printed("Recording the camera's view."));
	fake.drawn.clear();
	auto& steps = fake_video.steps;
	const std::string corner = "draw 10 230 320 240";
	CHECK(DrawFrame() == 3);
	CHECK((steps == std::vector<std::string>{ "save", "take", corner }));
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
	CHECK((steps == std::vector<std::string>{ "save", "take" }));
	// Slower than the video.
	params.frametime = 0.1f;
	for (int i = 0; i < 10; ++i)
		CHECK(DrawFrame() == 3);
	fake.console.clear();
	Command("bxt_camera_record");
	CHECK(Printed("Saved the video, 0:01: ") && Printed("test.mp4"));
	CHECK(fake_video.finished && std::abs(fake_video.frames - 63) <= 1 && fake_video.fps == 60);
	CHECK(fake_video.width == 640 && fake_video.height == 480);
	DrawFrame();
	CHECK(DrawFrame() == 1);
	fake.cvars["bxt_camera"] = "1";
	DrawFrame();
	steps.clear();
	CHECK(DrawFrame() == 3 && steps.empty());

	// It doesn't replace old videos.
	std::ofstream(videos / "test.mp4") << "old";
	fake.console.clear();
	Command("bxt_camera_record", { "test" });
	CHECK(Printed("There's already a video with this name"));
	std::filesystem::remove(videos / "test.mp4");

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
	fake.drawn.clear();
	DrawFrame();
	CHECK(fake.drawn == "Recording waits, there's no camera on this map");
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
	CHECK(Printed("The recording stopped because the camera's view was never drawn."));
	std::filesystem::remove(videos);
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

int main(int, char** argv)
{
	TestCameraViews();
	TestDemoEverything();
	TestPlugin();
	TestZoom();
	TestControl();
	TestDemo();
	TestVideo();
	TestRecording(std::filesystem::absolute(argv[0]).parent_path());
	TestSaved(std::filesystem::absolute(argv[0]).parent_path() / "cameras.txt");
	std::cout << checks - failures << " of " << checks << " checks passed\n";
	return failures != 0;
}
