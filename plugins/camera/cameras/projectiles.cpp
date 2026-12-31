// Finds what the player shoots and throws, for the cameras that follow it.

#include "scene.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace camera
{
	namespace projectiles
	{
		namespace
		{
			struct Flying
			{
				int entity;
				int number;
				std::string model;
				Vec3 last;
				float yaw;
				bool own;
				bool moved = false;
				double still = 0; // How long it didn't move, in seconds.
			};
			std::vector<Flying> flying;
			int last_number = 0;
			// The game can tell who shot something. Without that, it's the player's one if it starts near them.
			bool knows_owners = false;

			constexpr double STILL_SECONDS = 0.5;
			constexpr float STILL_DISTANCE = 0.05f; // In one frame.
			constexpr float NEAR_PLAYER = 300; // Bolts are already far away when they're seen for the first time.
			constexpr float TURN_SPEED = 100; // What is slower only rolls around, and the camera doesn't turn with it.

			bool IsProjectile(const cl_entity_t& entity)
			{
				if (!entity.model || entity.model->type != mod_studio)
					return false;
				std::string name(entity.model->name, strnlen(entity.model->name, sizeof(entity.model->name)));
				name.erase(0, name.rfind('/') + 1);
				for (auto& letter : name)
					letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
				// The same models lie around for picking them up, but those don't bounce.
				if (name == "w_grenade.mdl" || name == "w_satchel.mdl")
					return entity.curstate.movetype == MOVETYPE_BOUNCE;
				for (const auto other : { "grenade.mdl", "rpgrocket.mdl", "crossbow_bolt.mdl", "hornet.mdl", "w_squeak.mdl",
					// Opposing Force.
					"spore.mdl", "shock_effect.mdl", "w_penguin.mdl" })
					if (name == other)
						return true;
				return false;
			}

			float Distance(const Vec3& a, const Vec3& b)
			{
				return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
			}

			const Flying* FindFlying(const Shot& shot)
			{
				for (const auto& one : flying)
					if (shot.entity && one.number == shot.number)
						return &one;
				return nullptr;
			}
		}

		void Forget()
		{
			flying.clear();
			knows_owners = false;
		}

		void Update(double passed)
		{
			const auto client = game->Client();
			const auto player = game->LocalPlayer();
			if (!client || !player)
				return;
			std::vector<Flying> now;
			for (const int index : last_visible) {
				const auto entity = client->GetEntityByIndex(index);
				Target target;
				if (!entity || !IsProjectile(*entity) || !game->FindTarget(index, target))
					continue;
				const auto old = std::find_if(flying.begin(), flying.end(), [&](const Flying& one) { return one.entity == index && one.model == target.model; });
				if (old == flying.end()) {
					const int owner = entity->curstate.owner;
					knows_owners = knows_owners || owner == player->index;
					const bool own = owner == player->index || (owner == 0 && !knows_owners && Distance(target.center, player_head) < NEAR_PLAYER);
					now.push_back({ index, ++last_number, target.model, target.center, player_view.angles.y, own });
					continue;
				}
				auto one = *old;
				const float x = target.center.x - one.last.x, y = target.center.y - one.last.y;
				if (Distance(target.center, one.last) > STILL_DISTANCE) {
					one.moved = true;
					one.still = 0;
				} else {
					one.still += passed;
				}
				if (passed > 0 && std::hypot(x, y) / passed > TURN_SPEED)
					one.yaw = std::atan2(y, x) * 57.29578f;
				one.last = target.center;
				now.push_back(one);
			}
			flying = std::move(now);
		}

		bool Choose(Shot& shot)
		{
			const auto current = FindFlying(shot);
			if (current && current->still < STILL_SECONDS)
				return false;
			// What lay there before, such as a satchel charge that comes into view again, didn't move since then.
			const Flying* newest = nullptr;
			for (const auto& one : flying)
				if (one.own && one.moved && one.still < STILL_SECONDS && (!newest || one.number > newest->number))
					newest = &one;
			if (newest && (!current || newest->number > current->number)) {
				shot = { newest->entity, newest->number };
				return true;
			}
			if (!current)
				shot = {};
			return false;
		}

		bool Find(const Shot& shot, Target& target)
		{
			const auto found = FindFlying(shot);
			if (!found || !game->FindTarget(found->entity, target))
				return false;
			target.yaw = found->yaw;
			return true;
		}
	}
}
