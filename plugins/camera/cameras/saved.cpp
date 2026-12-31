#include "saved.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>

namespace camera
{
	namespace
	{
		const char AIMED[] = "aim", PROJECTILES[] = "projectiles";

		// "off", or how and what: "look player", "behind 8 models/zombie.mdl", "behind projectiles".
		void ParseFollow(std::istream& stream, SavedCamera& camera)
		{
			std::string how, what;
			Follow follow;
			stream >> how;
			if (how == "look" || how == "behind") {
				follow.mode = how == "look" ? Follow::Mode::LOOK : Follow::Mode::BEHIND;
				stream >> what;
				if (what != "player") {
					follow.entity = std::atoi(what.c_str());
					stream >> std::quoted(follow.model);
					if (what == PROJECTILES || what == AIMED)
						follow.what = what == AIMED ? Follow::What::AIMED : Follow::What::PROJECTILES;
					else if (follow.entity <= 0)
						return;
				}
			} else if (how != "off") {
				return;
			}
			if (stream)
				camera.follow = follow;
		}

		// Versions before 2.62 expect a model after every word that isn't "player", and then ignore what they don't know.
		void WriteFollow(std::ostream& stream, const Follow& follow)
		{
			stream << " follow ";
			if (follow.mode == Follow::Mode::OFF) {
				stream << "off";
				return;
			}
			stream << (follow.mode == Follow::Mode::LOOK ? "look " : "behind ");
			if (follow.what != Follow::What::ONE)
				stream << (follow.what == Follow::What::AIMED ? AIMED : PROJECTILES) << " \"\"";
			else if (follow.entity)
				stream << follow.entity << ' ' << std::quoted(follow.model);
			else
				stream << "player";
		}

		// "game" or "demo", how many points, and their places, angles, fields of view and times.
		void ParsePath(std::istream& stream, SavedCamera& camera)
		{
			std::string kind;
			size_t count = 0;
			stream >> kind >> count;
			if (!stream || (kind != "game" && kind != "demo") || count == 0 || count > Path::MOST_POINTS)
				return;
			Path path;
			path.demo = kind == "demo";
			for (size_t i = 0; i < count; ++i) {
				double values[7];
				for (auto& value : values)
					if (!(stream >> value) || std::abs(value) > 100000)
						return;
				PathPoint point;
				const auto number = [&](int which) { return static_cast<float>(values[which]); };
				point.place = { { number(0), number(1), number(2) }, { number(3), number(4), 0 } };
				point.fov = std::min(std::max(number(5), 1.0f), 170.0f);
				point.time = values[6];
				if (point.time < 0 || (i > 0 && point.time <= path.points.back().time))
					return;
				path.points.push_back(point);
			}
			camera.path = path;
		}

		void WritePath(std::ostream& stream, const Path& path)
		{
			stream << " path " << (path.demo ? "demo " : "game ") << path.points.size() << std::fixed << std::setprecision(3);
			for (const auto& point : path.points) {
				const auto& place = point.place;
				for (const double value : { place.origin.x, place.origin.y, place.origin.z, place.angles.x, place.angles.y, point.fov })
					stream << ' ' << value;
				stream << ' ' << point.time;
			}
			stream << std::defaultfloat << std::setprecision(6);
		}
	}

	bool ParseCamera(const std::string& line, SavedCamera& camera)
	{
		std::istringstream stream(line);
		// Some languages have a comma in numbers.
		stream.imbue(std::locale::classic());
		stream >> std::quoted(camera.map) >> std::quoted(camera.name);
		for (auto& value : camera.values)
			stream >> value;
		if (stream.fail() || !std::all_of(std::begin(camera.values), std::end(camera.values), [](double value) {
			return std::abs(value) <= 100000;
		}))
			return false;

		for (std::string name; stream >> name;) {
			if (name == "follow") {
				ParseFollow(stream, camera);
				continue;
			}
			if (name == "path") {
				ParsePath(stream, camera);
				continue;
			}
			if (name == "demo" || name == "folder") {
				camera.belongs.to = name == "demo" ? Belongs::To::DEMO : Belongs::To::FOLDER;
				stream >> std::quoted(camera.belongs.owner);
				continue;
			}
			double value;
			if (stream >> value)
				camera.settings[name] = value;
		}
		return true;
	}

	std::string CameraLine(const SavedCamera& camera)
	{
		std::ostringstream text;
		text.imbue(std::locale::classic());
		text << std::quoted(camera.map) << ' ' << std::quoted(camera.name) << std::fixed << std::setprecision(2);
		for (const auto value : camera.values)
			text << ' ' << value;
		text << std::defaultfloat << std::setprecision(6);
		for (const auto& setting : camera.settings)
			text << ' ' << setting.first << ' ' << setting.second;
		if (camera.follow)
			WriteFollow(text, *camera.follow);
		if (camera.belongs.to != Belongs::To::MAP)
			text << (camera.belongs.to == Belongs::To::DEMO ? " demo " : " folder ") << std::quoted(camera.belongs.owner);
		// Older versions don't read what comes after this.
		if (camera.path)
			WritePath(text, *camera.path);
		return text.str();
	}

	bool SameName(const std::string& a, const std::string& b)
	{
		return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) {
			return std::tolower(x) == std::tolower(y);
		});
	}

	SavedCameras::SavedCameras(std::filesystem::path path, std::string header)
		: path(std::move(path)), header(std::move(header))
	{
	}

	bool SavedCameras::ValidName(const std::string& name)
	{
		return !name.empty() && name.size() <= 64 && std::none_of(name.begin(), name.end(), [](unsigned char c) {
			return c < ' ' || c == '"' || c == '\\';
		});
	}

	std::vector<std::string> SavedCameras::Lines() const
	{
		std::vector<std::string> lines;
		std::ifstream file(path);
		for (std::string line; std::getline(file, line);)
			lines.push_back(line);
		return lines;
	}

	std::vector<SavedCamera> SavedCameras::All() const
	{
		std::vector<SavedCamera> cameras;
		for (const auto& line : Lines()) {
			SavedCamera camera;
			if (ParseCamera(line, camera))
				cameras.push_back(camera);
		}
		return cameras;
	}

	bool SavedCameras::Save(const std::vector<SavedCamera>& cameras, const std::vector<CameraKey>& removed) const
	{
		std::error_code error;
		const bool exists = std::filesystem::exists(path, error);
		// Don't lose the other cameras if the file can't be read.
		if (error || (exists && !std::ifstream(path)))
			return false;

		auto lines = Lines();
		if (!exists)
			lines.push_back(header);

		lines.erase(std::remove_if(lines.begin(), lines.end(), [&](const std::string& line) {
			SavedCamera camera;
			return ParseCamera(line, camera) && std::find(removed.begin(), removed.end(), camera.Key()) != removed.end();
		}), lines.end());

		for (const auto& camera : cameras) {
			const auto same = std::find_if(lines.begin(), lines.end(), [&](const std::string& line) {
				SavedCamera other;
				return ParseCamera(line, other) && other.Key() == camera.Key();
			});
			if (same != lines.end())
				*same = CameraLine(camera);
			else
				lines.push_back(CameraLine(camera));
		}

		return WriteLines(path, lines);
	}

	bool WriteLines(const std::filesystem::path& path, const std::vector<std::string>& lines)
	{
		std::error_code error;
		auto temporary = path;
		temporary += ".tmp";
		{
			std::ofstream file(temporary);
			for (const auto& line : lines)
				file << line << '\n';
			file.close();
			if (!file) {
				std::filesystem::remove(temporary, error);
				return false;
			}
		}
		std::filesystem::rename(temporary, path, error);
		return !error;
	}
}
