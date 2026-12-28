#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "cameras.hpp"

namespace camera
{
	struct SavedCamera
	{
		std::string map, name;
		// x, y, z, pitch, yaw and field of view.
		double values[6] = {};
		// These came later, so they can be missing.
		std::map<std::string, double> settings;
		std::optional<Follow> follow;
		std::optional<Path> path;
		Belongs belongs;

		CameraKey Key() const { return { belongs, map, name }; }
	};

	// The cameras are lines in a text file, which can also be edited. It's read again every time, so changes to it work
	// right away. Lines with something else in them stay as they are.
	class SavedCameras
	{
	public:
		static constexpr char CAMERAS_HEADER[] = "// Cameras saved with bxt_camera_save: map, name, x, y, z, pitch, yaw, field of view, settings";

		// The first line of a new file explains what's in it.
		explicit SavedCameras(std::filesystem::path path, std::string header = CAMERAS_HEADER);

		const std::filesystem::path& Path() const { return path; }
		static bool ValidName(const std::string& name);

		std::vector<SavedCamera> All() const;
		// Replaces the ones with the same key, after removing others. Returns false if the file couldn't be written.
		bool Save(const std::vector<SavedCamera>& cameras, const std::vector<CameraKey>& removed = {}) const;

	private:
		std::vector<std::string> Lines() const;

		const std::filesystem::path path;
		const std::string header;
	};

	// One line of such a file. Returns false if it's something else.
	bool ParseCamera(const std::string& line, SavedCamera& camera);
	std::string CameraLine(const SavedCamera& camera);
	// Replaces the file. The old one stays if something goes wrong in the middle.
	bool WriteLines(const std::filesystem::path& path, const std::vector<std::string>& lines);

	// Without the difference between upper and lower case, like for the names of maps on Windows.
	bool SameName(const std::string& a, const std::string& b);
}
