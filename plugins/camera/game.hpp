#pragma once

#include <bxt_plugin.h>
#include <hlsdk.hpp>

#include "camera.hpp"
#include "recording.hpp"
#include "sound.hpp"

namespace camera
{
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
		// While the engine shouldn't know about the demo, see demo_views.
		bool hides_demo = false;
		// While a demo is paused or goes somewhere else.
		bool video_waits = false;
		int CountVisible(unsigned char* player_set) override;
		void GetViewport(int viewport[4]) override;
		void SetScissor(const int* rectangle) override;
		void ClearToBlack() override;
		Picture NextPicture(double seconds) override { return video_waits ? Picture::CORNER : recording.Next(seconds); }
		bool BeginVideoPicture(const int window[4]) override { return recording.Begin(window); }
		bool LoadFile(const std::string& path, std::vector<uint8_t>& file) override;
		bool EntityOrigin(int entity, Vec3& origin) override;
		void EndVideoPicture(const CameraView& view) override { recording.End(view); }

		cl_enginefunc_t* Client() const;
		edict_t* PlayerEdict() const;

	private:
		const bxt_api* const api;
		bxt_plugin* const plugin;
		Recording& recording;
	};
}
