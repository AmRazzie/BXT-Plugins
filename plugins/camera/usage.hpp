// Counts which features are used, for finding out which ones aren't. This is only for testing and will be removed: delete
// usage.cpp and this file, and every line with "usage::". plugin.cpp has to call api->command() for all commands instead.
#pragma once

#include <string>
#include <vector>

#include "plugin.hpp"

namespace camera
{
	enum class MenuAction;

	namespace usage
	{
		// For a slider, where all changes in a short time are only one.
		constexpr const char* DRAGGING = "the menu, by dragging";

		bool On();
		void AddVariable(bxt_cvar* cvar, const char* name, const char* value);
		// Returns false if one of them can't be made. They are registered here, so that it's known who runs them.
		bool AddCommands(const std::vector<Command>& commands);

		void Button(MenuAction action, const std::string& how);
		// A command that something in the menu runs.
		void FromMenu(bxt_command_fn function);
		// Everything else, with one of the names in usage.cpp.
		void Other(const std::string& name);

		// The plugin changed this variable, for example because another camera is selected now.
		void Accept(bxt_cvar* cvar);
		// All variables that change before the end of this were changed by it.
		class Doing
		{
		public:
			explicit Doing(std::string what);
			~Doing();
			Doing(const Doing&) = delete;
			Doing& operator=(const Doing&) = delete;

		private:
			std::string what;
			bool on;
		};

		void Frame();
		void Unload();
	}
}
