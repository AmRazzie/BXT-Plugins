// What's in the tabs of the menu.
#pragma once

#include <optional>

#include "known.hpp"
#include "menu.hpp"

namespace hli::pages
{
	// The monster that is selected in the menu, while that's open.
	std::optional<KnownMonster> Selected();
	// Shows it in the tab for monsters.
	void Select(const KnownMonster& monster);
	// Its number can belong to another one from now on.
	void Forget();
}
