// All monsters with what the player chose for them, from the game or from the demo that plays. The rest of the plugin doesn't
// need to know which one it is.
#pragma once

#include "scene.hpp"

namespace hli
{
	struct KnownMonster : Monster // Its name is the one from the player.
	{
		std::string text; // What the player reads as its name.
		Choice choice = Choice::NONE;
		bool tracked = false; // It's shown, for any reason.

		bool Same(const KnownMonster& other) const { return id == other.id && entity == other.entity; }
	};

	std::vector<KnownMonster> Everyone(const scene::Want& want = {});
	// The same monster as it is now, or nothing if it's gone.
	std::optional<KnownMonster> Again(const KnownMonster& monster);
	// Reads what it thinks, if that isn't known yet. Returns false if it's gone.
	bool ReadMind(KnownMonster& monster);

	// Whether hli_npc_dead leaves the monster out. This doesn't apply to monsters that are tracked on their own.
	bool HiddenAsDead(const Monster& monster);
	bool TrackedByType(const Monster& monster);

	// Everything is only drawn for the tracked monsters. Without tracking, the monster is hidden, also if its type is tracked.
	void Track(const KnownMonster& monster, bool on);
	// For a type or a name, also with *. With hli_npc_track_all, this hides them or shows them again.
	void TrackType(const std::string& type, bool on);
	bool IsTypeTracked(const std::string& classname);
	// Also turns off hli_npc_track_all. The names stay, and what that leaves out.
	void StopTracking();
	// Without a name, it has the one from the game again.
	void Rename(const KnownMonster& monster, const std::string& name);

	std::vector<Script> AllScripts();
	bool ShowsRadius(const Script& script);
	// Of the closest one to the player, or of all.
	void ShowNearestRadius();
	void HideNearestRadius();

	// Why there are no monsters to see, or an empty text.
	std::string Problem();
	extern const char* const NO_DATA;
}
