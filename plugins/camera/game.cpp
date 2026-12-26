#include <algorithm>

#include "game.hpp"

#include <GL/gl.h>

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
		return client ? client->GetLocalPlayer() : nullptr;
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
		return hides_demo || (client && client->pDemoAPI->IsPlayingback());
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

	bool BxtGame::EntityOrigin(int index, Vec3& origin)
	{
		const auto client = Client();
		const auto player = client ? client->GetLocalPlayer() : nullptr;
		const auto entity = client ? client->GetEntityByIndex(index) : nullptr;
		// Otherwise it wasn't in the last packet, and it can be somewhere else by now.
		if (!player || !entity || !entity->model || entity->curstate.messagenum != player->curstate.messagenum)
			return false;
		origin = { entity->origin[0], entity->origin[1], entity->origin[2] };
		// Doors and other parts of the level have their origin somewhere else.
		if (entity->model->type == mod_brush) {
			origin.x += (entity->model->mins[0] + entity->model->maxs[0]) / 2;
			origin.y += (entity->model->mins[1] + entity->model->maxs[1]) / 2;
			origin.z += (entity->model->mins[2] + entity->model->maxs[2]) / 2;
		}
		return true;
	}

	void BxtGame::GetViewport(int viewport[4])
	{
		glGetIntegerv(GL_VIEWPORT, viewport);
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
