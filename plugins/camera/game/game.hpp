#pragma once

#include <functional>
#include <utility>

#include <bxt_plugin.h>
#include <hlsdk.hpp>

#include "camera.hpp"
#include "follow.hpp"
#include "recording.hpp"
#include "sound.hpp"

namespace camera
{
	// Where the game draws the model. Monsters move only ten times in a second, and it draws them in between.
	Place DrawnPlace(const cl_entity_t& entity, double time);

	// What the camera needs from the game.
	class BxtGame : public Camera::Game, public Mixer::Game
	{
	public:
		BxtGame(const bxt_api* api, bxt_plugin* plugin, Recording& recording);

		cl_entity_t* ViewModel() override;
		cl_entity_t* LocalPlayer() override;
		void AddVisibleEntity(int type, cl_entity_t* entity) override;
		bool LocalServer() override;
		bool VisibleSet(const Vec3& origin, unsigned char* player_set, std::vector<unsigned char>& out) override;
		bool RecordingDemo() override;
		bool PlayingDemo();
		// How fast the demo plays now, or 1. The time of the level has the same speed, but videos have the real time.
		double DemoSpeed();
		// While a demo is paused or goes somewhere else.
		bool video_waits = false;
		// Draws what the next picture for the video shouldn't have, but the camera's picture on the screen.
		std::function<void()> only_on_screen;
		int CountVisible(unsigned char* player_set) override;
		void GetViewport(int viewport[4]) override;
		void SetScissor(const int* rectangle) override;
		void ClearToBlack() override;
		Picture NextPicture(double seconds) override { return video_waits ? Picture::CORNER : recording.Next(seconds / DemoSpeed()); }
		bool BeginVideoPicture(const int window[4]) override { return recording.Begin(window); }
		bool LoadFile(const std::string& path, std::vector<uint8_t>& file) override;
		bool EntityOrigin(int entity, Vec3& origin) override;
		// Returns false if the entity isn't there now.
		bool FindTarget(int entity, Target& target);
		// How much of the way is free, from 0 to 1. Only the level counts, without doors and other moving parts.
		float Trace(const Vec3& from, const Vec3& to);
		// The same with everything that's solid for the player, as far as the engine knows.
		float TraceSolid(const Vec3& from, const Vec3& to);
		// The matrix from the level to the screen, column by column, of the view that the engine draws now.
		void GetProjection(float matrix[16]);
		void EndVideoPicture(const CameraView& view) override { recording.End(view, std::exchange(only_on_screen, nullptr)); }

		cl_enginefunc_t* Client() const;
		edict_t* PlayerEdict() const;

	private:
		const bxt_api* const api;
		bxt_plugin* const plugin;
		Recording& recording;
	};
}
