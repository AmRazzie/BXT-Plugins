// Which cameras are used now: the ones of the map, or the ones that were saved for a demo or a folder of demos.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "saves.hpp"

namespace camera
{
	extern std::unique_ptr<Saves> saves;
	void OpenSaves();

	// In every frame and before a new level. Loads what belongs to the map or demo, and saves changes to the automatic save.
	void UpdateSetup();
	// Saves changes at once, before the game or the plugin ends.
	void FinishSetup();

	// For what the cameras are now.
	SavePlace UsedPlace();
	// All cameras there, and a text that only changes when the player changed something.
	std::vector<SavedCamera> UsedCameras();
	std::string CamerasText(const std::vector<SavedCamera>& cameras);
	// Instead of all these. The save that they are from stays the same.
	void PutCameras(const std::vector<SavedCamera>& cameras);
	// The save that they are from, which can be the automatic one, or an empty text.
	std::string UsedSave();
	bool SetupChanged();
	// What the player can save them for now. The first one is what fits best.
	std::vector<SavePlace> PossiblePlaces();
	std::string PlaceText(const SavePlace& place); // Such as "the demo runs/run_1".

	// These return what's wrong, or an empty text.
	std::string SaveSetup(const SavePlace& place, const std::string& name, bool replace);
	std::string LoadSetup(const Save& save);
	std::string RenameSave(const Save& save, const std::string& name);
	std::string DeleteSave(const Save& save);

	// Goes up when files changed.
	int SavesVersion();
}
