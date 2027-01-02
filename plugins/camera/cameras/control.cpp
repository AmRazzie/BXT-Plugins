// Flying the camera with the player's keys and mouse.

#include "scene.hpp"

#include <cmath>
#include <utility>

#include "demo.hpp"
#include "game_menu.hpp"
#include "hud.hpp"
#include "mouse.hpp"
#include "usage.hpp"

namespace camera
{
	// Moving the camera instead of the player.
	namespace control
	{
		bool enabled = false;
		Mouse mouse = Mouse::UNKNOWN;
		bool in_game = false;
		bool engine_asks = false, turned_by_engine = false;
		std::map<int, std::string> held;
		void (__cdecl* original)(float, usercmd_t*, int);
		bool mouse_started = false;

		namespace
		{
			constexpr float DEFAULT_SPEED = 320;
			unsigned short player_buttons = 0;
			StillPointer still;

			void Move(Place& placed, const usercmd_t& cmd, float frame_time)
			{
				const float angles[] = { placed.angles.x, placed.angles.y, placed.angles.z };
				float forward[3], right[3], up[3];
				AngleVectors(angles, forward, right, up);
				// Up and down are the same as in water, but they always go straight up and down.
				float vertical = cmd.upmove;
				const float speed = std::max({ std::abs(cmd.forwardmove), std::abs(cmd.sidemove), DEFAULT_SPEED });
				if (cmd.buttons & IN_JUMP)
					vertical += speed;
				if (cmd.buttons & IN_DUCK)
					vertical -= speed;
				// Loading can take long, and the camera shouldn't jump after it.
				const float time = std::min(std::max(frame_time, 0.0f), 0.1f) * Number(cvars.speed, MIN_SPEED, MAX_SPEED);
				placed.origin.x += (forward[0] * cmd.forwardmove + right[0] * cmd.sidemove) * time;
				placed.origin.y += (forward[1] * cmd.forwardmove + right[1] * cmd.sidemove) * time;
				placed.origin.z += (forward[2] * cmd.forwardmove + right[2] * cmd.sidemove + vertical) * time;
			}

			// Without mouse look, the game uses the mouse to walk instead of looking up and down. The player may not use
			// it, or something turned it off with -mlook, so it's always on for the time of this.
			struct MouseLook
			{
				struct Button
				{
					int down[2], state;
				};

				Button* button = nullptr;
				int old = 0;

				MouseLook()
				{
					if (const auto find = reinterpret_cast<Button* (__cdecl*)(const char*)>(api->symbol(plugin, "client", "KB_Find")))
						button = find("in_mlook");
					if (button)
						old = std::exchange(button->state, button->state | 1);
				}

				~MouseLook()
				{
					if (button)
						button->state = old;
				}
			};

			// With +strafe, the game walks with the mouse instead of turning. A demo can also have that from the player who
			// recorded it. These make the mouse so strong that it's easy to see in the movement, and then how far it went.
			struct MouseWalk
			{
				static constexpr float STRENGTH = 10000000, LEAST = 100000;

				struct Variable
				{
					cvar_t* cvar;
					float old;

					Variable(const char* name, float value)
						: cvar(FindVariable(name)), old(cvar ? cvar->value : 0)
					{
						if (cvar)
							cvar->value = value;
					}

					~Variable()
					{
						if (cvar)
							cvar->value = old;
					}
				};

				const Variable side{ "m_side", STRENGTH }, forward{ "m_forward", STRENGTH }, strafe{ "lookstrafe", 0 };

				// Returns false if the mouse didn't do this.
				bool Read(const usercmd_t& cmd, float& x, float& y) const
				{
					const auto moved = [](const Variable& variable, float movement) {
						return variable.cvar && std::abs(movement) > LEAST ? movement / STRENGTH : 0;
					};
					x = moved(side, cmd.sidemove);
					// In noclip, the mouse goes up and down instead.
					y = -moved(forward, cmd.forwardmove) - moved(forward, cmd.upmove);
					return x != 0 || y != 0;
				}
			};

			void Turn(cl_enginefunc_t& client, Place& placed, float frame_time, usercmd_t* cmd)
			{
				// The game turns the camera as if it was the player, with the same sensitivity and limits.
				auto& angles = placed.angles;
				float player[3], turned[] = { angles.x, angles.y, 0 };
				client.GetViewAngles(player);
				client.SetViewAngles(turned);
				float x = 0, y = 0;
				bool walked;
				{
					const MouseLook look;
					const MouseWalk walk;
					original(frame_time, cmd, 1);
					walked = walk.Read(*cmd, x, y);
				}
				client.GetViewAngles(turned);
				if (walked) {
					// The mouse doesn't move anymore, so this is only the player's keys.
					usercmd_t keys = {};
					original(0, &keys, 1);
					cmd->forwardmove = keys.forwardmove;
					cmd->sidemove = keys.sidemove;
					cmd->upmove = keys.upmove;
					const auto setting = [&](const char* name) { return client.pfnGetCvarFloat(const_cast<char*>(name)); };
					turned[1] -= setting("m_yaw") * x;
					turned[0] = std::min(std::max(turned[0] + setting("m_pitch") * y, -89.0f), 89.0f);
				}
				client.SetViewAngles(player);
				angles = { turned[0], turned[1], 0 };
			}

			// The movement from the keys that are held now.
			usercmd_t Keys()
			{
				const auto pressed = [](const char* command) {
					return std::any_of(held.begin(), held.end(), [&](const auto& key) { return key.second == command; });
				};
				usercmd_t cmd = {};
				float forward = static_cast<float>(pressed("+forward") - pressed("+back"));
				float side = static_cast<float>(pressed("+moveright") - pressed("+moveleft"));
				// The same speed in all directions.
				const float speed = DEFAULT_SPEED * (pressed("+speed") ? 0.3f : 1) / (forward != 0 && side != 0 ? std::sqrt(2.0f) : 1);
				cmd.forwardmove = forward * speed;
				cmd.sidemove = side * speed;
				if (pressed("+jump"))
					cmd.buttons |= IN_JUMP;
				if (pressed("+duck"))
					cmd.buttons |= IN_DUCK;
				return cmd;
			}

			// With the mouse, while a demo plays.
			void TurnInDemo(cl_enginefunc_t& client, Place& placed, double now)
			{
				// Then the game has already used the mouse.
				if (std::exchange(turned_by_engine, false)) {
					mouse_started = false;
					return;
				}
				auto& angles = placed.angles;
				const auto old = angles;
				usercmd_t unused = {};
				Turn(client, placed, 0, &unused);
				const bool turned = angles.x != old.x || angles.y != old.y;

				// Some versions of the game don't use the mouse in demos.
				int x = 0, y = 0;
				if (turned && mouse == Mouse::UNKNOWN)
					mouse = Mouse::GAME;
				if (mouse == Mouse::GAME || !in_game || !MovePointer(client.GetWindowCenterX(), client.GetWindowCenterY(), x, y)) {
					mouse_started = false;
					return;
				}
				// The first time only puts the pointer in the middle.
				if (!std::exchange(mouse_started, true)) {
					still = {};
					return;
				}
				if (!still.Correct(x, y, now))
					return;
				mouse = Mouse::OWN;
				const auto setting = [&](const char* name) { return client.pfnGetCvarFloat(const_cast<char*>(name)); };
				const float speed = setting("sensitivity");
				angles.y -= setting("m_yaw") * speed * x;
				angles.y -= 360 * std::floor((angles.y + 180) / 360);
				angles.x = std::min(std::max(angles.x + setting("m_pitch") * speed * y, -89.0f), 89.0f);
			}

			// The player moves and aims to where the camera looks. The camera is a bit above and looks down, which doesn't count.
			bool TurnsPlayer(const PlacedCamera& camera, const usercmd_t& cmd)
			{
				return Enabled(cvars.orbit_player) && camera.follow.Player()
					&& (cmd.forwardmove != 0 || cmd.sidemove != 0 || cmd.buttons & (IN_ATTACK | IN_ATTACK2 | IN_USE));
			}

			// What the mouse turns, with the camera itself for flying it.
			template<typename T>
			void TurnOrbit(Orbit& orbit, const T& turn)
			{
				Place place = {};
				place.angles = { orbit.tilt, orbit.yaw, 0 };
				turn(place);
				orbit.tilt = place.angles.x;
				orbit.yaw = place.angles.y;
			}

			// For turning a camera in the menu.
			int turned_camera = 0; // Its id, or 0.
			bool started_orbit = false; // Before that, the mouse didn't turn it.

			PlacedCamera* TurnedInMenu()
			{
				const auto camera = turned_camera && MenuHasMouse() ? freecam::Flies() ? &*freecam::camera : Selected() : nullptr;
				return camera && camera->id == turned_camera && !camera->locked ? camera : nullptr;
			}

			template<typename T>
			void TurnInMenu(PlacedCamera& camera, const T& turn)
			{
				if (!control::enabled && camera.follow.mode == Follow::Mode::BEHIND) {
					TurnOrbit(camera.orbit, turn);
					return;
				}
				auto place = camera.place;
				turn(place);
				if (control::enabled)
					camera.place = place;
				else if (place.angles.x != camera.place.angles.x || place.angles.y != camera.place.angles.y)
					camera.Put(place);
			}

			// The player stands still, and keeps ducking if they did before.
			void StopPlayer(usercmd_t& cmd)
			{
				cmd.forwardmove = cmd.sidemove = cmd.upmove = 0;
				cmd.buttons = player_buttons & IN_DUCK;
				cmd.impulse = 0;
				cmd.weaponselect = 0;
			}
		}

		PlacedCamera* Orbiting()
		{
			if (enabled || freecam::camera || !Enabled(cvars.show))
				return nullptr;
			const auto placed = Selected();
			return placed && placed->orbit.on && placed->orbit.ready ? placed : nullptr;
		}

		bool Turning()
		{
			return TurnedInMenu() != nullptr;
		}

		bool Held()
		{
			return turned_camera != 0;
		}

		std::string StartTurning()
		{
			StopTurning();
			if (!original)
				return "CL_CreateMove couldn't be hooked in this game, so the camera can't be turned.";
			if (freecam::Flies()) {
				turned_camera = freecam::camera->id;
				return "";
			}
			const auto placed = Selected();
			if (!placed)
				return "There's no camera on this map.";
			if (placed->locked)
				return "This camera is locked.";
			if (!enabled && placed->follow.mode == Follow::Mode::LOOK)
				return "This camera turns by itself to what it follows.";
			if (!enabled && placed->follow.mode == Follow::Mode::BEHIND) {
				if (!Enabled(cvars.show))
					return "The picture of the camera is hidden, so it doesn't move now.";
				started_orbit = !placed->orbit.on;
				placed->orbit.on = true;
			} else if (!enabled && placed->path.moves) {
				if (game->PlayingDemo() && !demo::Paused())
					return "This camera moves along its campath. Pause the demo to turn it.";
				// The field of view was the one of the path.
				SetNumber(cvars.fov, placed->fov = placed->path.fov);
				usage::Accept(cvars.fov);
			}
			turned_camera = placed->id;
			return "";
		}

		void StopTurning()
		{
			// The camera keeps the angle.
			if (std::exchange(started_orbit, false))
				for (auto& list : cameras)
					for (size_t i = 0; i < list.second.All().size(); ++i)
						if (list.second.At(i).id == turned_camera)
							list.second.At(i).orbit = {};
			turned_camera = 0;
		}

		void Reset()
		{
			StopTurning();
			freecam::Remove();
			enabled = false;
			mouse = Mouse::UNKNOWN;
			held.clear();
		}

		// Not every engine asks for the player's keys while a demo plays, so this does. It uses the real time, because the
		// demo can be paused.
		void Demo()
		{
			static double last = 0;
			const double now = Now();
			const auto frame_time = static_cast<float>(std::min(now - last, 0.1));
			last = now;
			const auto client = game->Client();
			if (!original || !client || !game->PlayingDemo())
				return;
			if (MenuHasMouse()) {
				if (const auto camera = TurnedInMenu()) {
					TurnInMenu(*camera, [&](Place& place) { TurnInDemo(*client, place, now); });
				} else if (!MenuPointerShared()) {
					Place pointer = {};
					TurnInDemo(*client, pointer, now);
					MoveMenuPointer(*client, pointer.angles);
				}
				if (const auto placed = enabled && MenuSharesKeys() ? ViewedCamera() : nullptr)
					Move(placed->place, Keys(), frame_time);
				return;
			}
			if (const auto camera = Orbiting()) {
				TurnOrbit(camera->orbit, [&](Place& place) { TurnInDemo(*client, place, now); });
				return;
			}
			const auto placed = enabled ? ViewedCamera() : nullptr;
			if (!placed)
				return;
			// The demo also has the keys of the player who recorded it, so the game's own movement isn't used.
			Move(placed->place, Keys(), frame_time);
			TurnInDemo(*client, placed->place, now);
		}

		void __cdecl CL_CreateMove(float frame_time, usercmd_t* cmd, int active)
		{
			const auto client = game->Client();
			const auto placed = enabled && active && client ? ViewedCamera() : nullptr;
			const bool demo = game->PlayingDemo();
			engine_asks = demo && active;
			if (active && client && MenuHasMouse()) {
				float player[3];
				client->GetViewAngles(player);
				if (const auto camera = TurnedInMenu()) {
					TurnInMenu(*camera, [&](Place& place) { Turn(*client, place, frame_time, cmd); });
				} else {
					Place pointer = {};
					Turn(*client, pointer, frame_time, cmd);
					MoveMenuPointer(*client, pointer.angles);
				}
				turned_by_engine = demo;
				if (placed && !demo && MenuSharesKeys())
					Move(placed->place, *cmd, frame_time);
				if (enabled)
					StopPlayer(*cmd);
				for (int i = 0; i < 3; ++i)
					cmd->viewangles[i] = player[i];
				return;
			}
			if (const auto camera = active && client ? Orbiting() : nullptr) {
				float player[3];
				client->GetViewAngles(player);
				TurnOrbit(camera->orbit, [&](Place& place) { Turn(*client, place, frame_time, cmd); });
				if (demo) {
					turned_by_engine = true;
					return;
				}
				player_buttons = cmd->buttons;
				if (TurnsPlayer(*camera, *cmd)) {
					player[0] = camera->orbit.tilt;
					player[1] = camera->orbit.yaw;
					client->SetViewAngles(player);
				}
				for (int i = 0; i < 3; ++i)
					cmd->viewangles[i] = player[i];
				return;
			}
			if (demo && placed) {
				turned_by_engine = true;
				Turn(*client, placed->place, frame_time, cmd);
				return;
			}
			if (!placed) {
				original(frame_time, cmd, active);
				if (!enabled)
					player_buttons = cmd->buttons;
				return;
			}

			float player[3];
			client->GetViewAngles(player);
			Turn(*client, placed->place, frame_time, cmd);
			Move(placed->place, *cmd, frame_time);

			StopPlayer(*cmd);
			for (int i = 0; i < 3; ++i)
				cmd->viewangles[i] = player[i];
		}
	}
}
