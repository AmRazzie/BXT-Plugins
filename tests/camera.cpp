#include <array>
#include <cmath>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <bxt_plugin.h>
#include <hlsdk.hpp>

#include "camera.hpp"

#ifndef _WIN32
#include <GL/gl.h>
#endif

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
	int visible_count = 1;
	int CountVisible(unsigned char*) override { return visible_count; }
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

#ifndef _WIN32
static bool gl_scissor = false;
extern "C" {
	void glGetIntegerv(GLenum, GLint* v) { v[0] = v[1] = 0; v[2] = 640; v[3] = 480; }
	void glGetFloatv(GLenum, GLfloat*) {}
	void glClearColor(GLclampf, GLclampf, GLclampf, GLclampf) {}
	void glClear(GLbitfield) {}
	void glEnable(GLenum) { gl_scissor = true; }
	void glDisable(GLenum) { gl_scissor = false; }
	void glScissor(GLint, GLint, GLsizei, GLsizei) {}
}
#endif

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
	std::vector<cl_entity_t*> visible;
	cl_enginefunc_t client{};
	enginefuncs_t server{};
	globalvars_t globals{};
	demo_api_t demo{};
	std::array<edict_t, 20> edicts{};
	std::array<cl_entity_t, 20> entities{};
	model_t model{};
	void* effects_target = nullptr;
	void* effects_detour = nullptr;
	int effects_hooks = 0;
};
static Fake fake;

template<typename T>
static T* Detour(const char* name)
{
	return reinterpret_cast<T*>(fake.detours[name]);
}

static void Command(const char* name, std::vector<const char*> args = {})
{
	args.insert(args.begin(), name);
	fake.commands[name](nullptr, static_cast<int>(args.size()), args.data(), nullptr);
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
		return std::string(name) == "HUD_TempEntUpdate" ? reinterpret_cast<void*>(GameEffects) : nullptr;
	};
	api.hook = [](bxt_plugin*, void* target, void* detour, void** original) {
		++fake.effects_hooks;
		*original = fake.effects_target = target;
		fake.effects_detour = detour;
		return 1;
	};
	api.unhook = [](bxt_plugin*, void*) { fake.effects_detour = nullptr; return 1; };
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
	CHECK(fake.effects_hooks == 1);
	Detour<void __cdecl()>("client:HUD_Init")();
	CHECK(fake.effects_hooks == 2 && fake.effects_detour);
	DrawFrame();
	CHECK(fake.effects_hooks == 2);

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
	#ifndef _WIN32
	CHECK(!gl_scissor);
	#endif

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
	const auto update = reinterpret_cast<decltype(&GameEffects)>(fake.effects_detour);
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

int main()
{
	TestCameraViews();
	TestPlugin();
	std::cout << checks - failures << " of " << checks << " checks passed\n";
	return failures != 0;
}
