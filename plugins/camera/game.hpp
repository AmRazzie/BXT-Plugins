#pragma once

#include <bxt_plugin.h>
#include <hlsdk.hpp>

#include "camera.hpp"
#include "recording.hpp"

namespace camera
{
	// What the camera needs from the game.
	class BxtGame : public Camera::Game
	{
	public:
		BxtGame(const bxt_api* api, bxt_plugin* plugin, Recording& recording);

		cl_entity_t* ViewModel() override;
		cl_entity_t* LocalPlayer() override;
		void AddVisibleEntity(int type, cl_entity_t* entity) override;
		bool LocalServer() override;
		bool VisibleSet(const Vec3& origin, unsigned char* player_set, std::vector<unsigned char>& out) override;
		bool RecordingDemo() override;
		int CountVisible(unsigned char* player_set) override;
		void GetViewport(int viewport[4]) override;
		void SetScissor(const int* rectangle) override;
		void ClearToBlack() override;
		Picture NextPicture(double seconds) override { return recording.Next(seconds); }
		bool BeginVideoPicture(const int window[4]) override { return recording.Begin(window); }
		void EndVideoPicture() override { recording.End(); }

		cl_enginefunc_t* Client() const;
		edict_t* PlayerEdict() const;

	private:
		const bxt_api* const api;
		bxt_plugin* const plugin;
		Recording& recording;
	};
}
