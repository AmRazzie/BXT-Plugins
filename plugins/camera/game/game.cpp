#include <algorithm>
#include <cmath>

#include "game.hpp"

#include <GL/gl.h>

#include "HLSDK/common/pmtrace.h"

#include "demo.hpp"

namespace camera
{
	BxtGame::BxtGame(const bxt_api* api, bxt_plugin* plugin, Recording& recording)
		: api(api)
		, plugin(plugin)
		, recording(recording)
	{
	}

	cl_enginefunc_t* BxtGame::Client() const
	{
		return static_cast<cl_enginefunc_t*>(api->get_interface(plugin, "cl_enginefuncs"));
	}

	edict_t* BxtGame::PlayerEdict() const
	{
		return static_cast<edict_t*>(api->get_interface(plugin, "player"));
	}

	cl_entity_t* BxtGame::ViewModel()
	{
		const auto client = Client();
		return client ? client->GetViewModel() : nullptr;
	}

	cl_entity_t* BxtGame::LocalPlayer()
	{
		const auto client = Client();
		const auto player = client ? client->GetLocalPlayer() : nullptr;
		// The engine calculates this from the start of its list of entities. While a level loads there's none, and then it's a
		// low number and not a real address.
		constexpr uintptr_t LOWEST = 0x10000;
		return reinterpret_cast<uintptr_t>(player) < LOWEST ? nullptr : player;
	}

	void BxtGame::AddVisibleEntity(int type, cl_entity_t* entity)
	{
		if (const auto client = Client())
			client->CL_CreateVisibleEntity(type, entity);
	}

	bool BxtGame::LocalServer()
	{
		const auto client = Client();
		return client && PlayerEdict() && !client->pDemoAPI->IsPlayingback();
	}

	bool BxtGame::RecordingDemo()
	{
		const auto client = Client();
		return client && PlayerEdict() && client->pDemoAPI->IsRecording();
	}

	bool BxtGame::PlayingDemo()
	{
		const auto client = Client();
		return client && client->pDemoAPI->IsPlayingback();
	}

	double BxtGame::DemoSpeed()
	{
		return PlayingDemo() && demo::HasClock() ? demo::Speed() : 1;
	}

	bool BxtGame::VisibleSet(const Vec3& origin, unsigned char* player_set, std::vector<unsigned char>& out)
	{
		const auto client = Client();
		const auto server = static_cast<enginefuncs_t*>(api->get_interface(plugin, "enginefuncs"));
		const auto world = client ? client->GetEntityByIndex(0) : nullptr;
		if (!server || !world || !world->model || world->model->numleafs <= 0)
			return false;

		// One bit for each leaf, rounded up like in the engine.
		const size_t size = static_cast<size_t>((world->model->numleafs + 31) >> 3);
		// The engine has one buffer for this, which already has the player's set.
		const std::vector<unsigned char> saved(player_set, player_set + size);
		float point[] = { origin.x, origin.y, origin.z };
		const auto result = server->pfnSetFatPVS(point);
		if (result)
			out.assign(result, result + size);
		std::copy(saved.begin(), saved.end(), player_set);
		return result != nullptr;
	}

	int BxtGame::CountVisible(unsigned char* player_set)
	{
		const auto server = static_cast<enginefuncs_t*>(api->get_interface(plugin, "enginefuncs"));
		const auto globals = static_cast<globalvars_t*>(api->get_interface(plugin, "globals"));
		const auto edicts = static_cast<edict_t*>(api->get_interface(plugin, "edicts"));
		if (!server || !globals || !edicts)
			return 0;

		int visible = 0;
		for (int i = 1; i < globals->maxEntities; ++i) {
			const auto ent = edicts + i;
			// The ones that were never used are filled with zeros.
			if (!ent->free && ent->pvPrivateData && ent->v.modelindex && !(ent->v.effects & EF_NODRAW)
				&& server->pfnCheckVisibility(ent, player_set))
				++visible;
		}
		return visible;
	}

	bool BxtGame::LoadFile(const std::string& path, std::vector<uint8_t>& file)
	{
		const auto client = Client();
		std::string name = path;
		int size = 0;
		// 5 is a normal allocation, which COM_FreeFile() frees.
		const auto data = client ? client->COM_LoadFile(&name[0], 5, &size) : nullptr;
		if (!data)
			return false;
		file.assign(data, data + size);
		client->COM_FreeFile(data);
		return true;
	}

	Place DrawnPlace(const cl_entity_t& entity, double time)
	{
		Place place{ { entity.origin[0], entity.origin[1], entity.origin[2] }, { entity.angles[0], entity.angles[1], entity.angles[2] } };
		if (!entity.model || entity.model->type != mod_studio || entity.curstate.movetype != MOVETYPE_STEP)
			return place;
		// The same as the game does for drawing the model. It reaches the newest place only when the next one should come.
		const auto& last = entity.latched;
		const double between = entity.curstate.animtime - last.prevanimtime;
		double part = -1;
		if (between != 0 && time < entity.curstate.animtime + 1)
			part += (time - entity.curstate.animtime) / between;
		const auto move = [part](float& now, float before) { now += static_cast<float>((now - before) * part); };
		move(place.origin.x, last.prevorigin[0]);
		move(place.origin.y, last.prevorigin[1]);
		move(place.origin.z, last.prevorigin[2]);
		// The shorter way around.
		const auto turn = [part](float& now, float before) { now += static_cast<float>(std::remainder(now - before, 360.0) * part); };
		turn(place.angles.x, last.prevangles[0]);
		turn(place.angles.y, last.prevangles[1]);
		turn(place.angles.z, last.prevangles[2]);
		return place;
	}

	bool BxtGame::EntityOrigin(int index, Vec3& origin)
	{
		const auto client = Client();
		const auto player = LocalPlayer();
		const auto entity = client ? client->GetEntityByIndex(index) : nullptr;
		// Otherwise it wasn't in the last packet, and it can be somewhere else by now.
		if (!player || !entity || !entity->model || entity->curstate.messagenum != player->curstate.messagenum)
			return false;
		origin = DrawnPlace(*entity, client->GetClientTime ? client->GetClientTime() : 0).origin;
		// Doors and other parts of the level have their origin somewhere else.
		if (entity->model->type == mod_brush) {
			origin.x += (entity->model->mins[0] + entity->model->maxs[0]) / 2;
			origin.y += (entity->model->mins[1] + entity->model->maxs[1]) / 2;
			origin.z += (entity->model->mins[2] + entity->model->maxs[2]) / 2;
		}
		return true;
	}

	bool BxtGame::FindTarget(int index, Target& target)
	{
		const auto client = Client();
		const auto entity = client ? client->GetEntityByIndex(index) : nullptr;
		if (!EntityOrigin(index, target.center))
			return false;
		const auto drawn = DrawnPlace(*entity, client->GetClientTime ? client->GetClientTime() : 0);
		target.yaw = drawn.angles.y;
		target.model.assign(entity->model->name, strnlen(entity->model->name, sizeof(entity->model->name)));
		target.brush = entity->model->type == mod_brush;
		const float* mins = entity->curstate.mins;
		const float* maxs = entity->curstate.maxs;
		if (target.brush) {
			mins = entity->model->mins;
			maxs = entity->model->maxs;
		} else if (maxs[2] > mins[2]) {
			// The origin of most monsters is at their feet.
			target.center.z += (mins[2] + maxs[2]) / 2;
		} else if (entity->curstate.movetype == MOVETYPE_STEP) {
			target.center.z += 32;
		}
		target.feet = maxs[2] > mins[2] ? target.center.z - (maxs[2] - mins[2]) / 2 : drawn.origin.z;
		auto above = target.center, below = target.center;
		above.z = target.feet + 8;
		below.z = target.feet - 2;
		target.on_ground = target.brush || Trace(above, below) < 1;
		target.radius = std::max({ (maxs[0] - mins[0]) / 2, (maxs[1] - mins[1]) / 2, (maxs[2] - mins[2]) / 2, 8.0f });
		// Some have no size, and a monster is about as big as the player then.
		const bool monster = maxs[2] <= mins[2] && entity->curstate.movetype == MOVETYPE_STEP;
		const auto half = [&](int axis, float least) { return std::max((maxs[axis] - mins[axis]) / 2, least); };
		target.half = { half(0, monster ? 16.0f : 4.0f), half(1, monster ? 16.0f : 4.0f), half(2, monster ? 32.0f : 4.0f) };
		return true;
	}

	namespace
	{
		// Returns where the line gets into something solid, or 1. The line is only the part between two fractions of it.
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
	}

	float BxtGame::Trace(const Vec3& from, const Vec3& to)
	{
		const auto client = Client();
		const auto world = client ? client->GetEntityByIndex(0) : nullptr;
		if (!world || !world->model)
			return 1;
		const auto& hull = world->model->hulls[0];
		if (!hull.clipnodes || !hull.planes)
			return 1;
		const Vec3 way = { to.x - from.x, to.y - from.y, to.z - from.z };
		const float free = TraceNode(hull, hull.firstclipnode, 0, 1, from, way, 0);
		// If it starts in a wall, there's nothing better.
		return free > 0 ? free : 1;
	}

	float BxtGame::TraceSolid(const Vec3& from, const Vec3& to)
	{
		const auto client = Client();
		if (!client || !client->PM_TraceLine)
			return 1;
		float start[] = { from.x, from.y, from.z }, end[] = { to.x, to.y, to.z };
		constexpr int SOLID_ONLY = 0, POINT_HULL = 2, IGNORE_NONE = -1;
		const auto trace = client->PM_TraceLine(start, end, SOLID_ONLY, POINT_HULL, IGNORE_NONE);
		return trace && !trace->startsolid ? trace->fraction : 1;
	}

	void BxtGame::GetViewport(int viewport[4])
	{
		glGetIntegerv(GL_VIEWPORT, viewport);
	}

	void BxtGame::GetProjection(float matrix[16])
	{
		float projection[16] = {}, view[16] = {};
		glGetFloatv(GL_PROJECTION_MATRIX, projection);
		glGetFloatv(GL_MODELVIEW_MATRIX, view);
		for (int column = 0; column < 4; ++column)
			for (int row = 0; row < 4; ++row) {
				float& sum = matrix[column * 4 + row] = 0;
				for (int i = 0; i < 4; ++i)
					sum += projection[i * 4 + row] * view[column * 4 + i];
			}
	}

	void BxtGame::SetScissor(const int* rectangle)
	{
		if (rectangle) {
			glEnable(GL_SCISSOR_TEST);
			glScissor(rectangle[0], rectangle[1], rectangle[2], rectangle[3]);
		} else {
			glDisable(GL_SCISSOR_TEST);
		}
	}

	void BxtGame::ClearToBlack()
	{
		float color[4] = {};
		glGetFloatv(GL_COLOR_CLEAR_VALUE, color);
		glClearColor(0, 0, 0, 1);
		glClear(GL_COLOR_BUFFER_BIT);
		glClearColor(color[0], color[1], color[2], color[3]);
	}
}
