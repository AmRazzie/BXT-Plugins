-- Which monsters hli_npc_track_all leaves out.

local SEPARATOR = "|"

-- There can be many of these, and what they think is rarely interesting.
local DEFAULTS = {
	"monster_cockroach", "monster_barnacle", "monster_satchel", "monster_turret", "monster_miniturret", "monster_sentry",
}

-- All of them in one variable, so that they are remembered after restarting the game.
local saved = bxt.cvar("hli_npc_track_excluded", table.concat(DEFAULTS, SEPARATOR))

local filter = {}

local parsed_from, parsed = nil, {}

-- Upper and lower case are the same, and * is any text.
function filter.pattern(name)
	local escaped = string.gsub(string.lower(name), "[%^%$%(%)%%%.%[%]%+%-%?]", "%%%0")
	return "^" .. string.gsub(escaped, "%*+", ".*") .. "$"
end

local function all()
	local value = saved:string()
	if value ~= parsed_from then
		parsed_from, parsed = value, {}
		for _, name in string.split(value, SEPARATOR) do
			if name ~= "" then
				table.insert(parsed, { name = name, pattern = filter.pattern(name) })
			end
		end
	end
	return parsed
end

local function save(names)
	saved:set(table.concat(names, SEPARATOR))
end

function filter.names()
	local names = {}
	for _, entry in all() do
		table.insert(names, entry.name)
	end
	return names
end

local function position(name)
	for i, other in filter.names() do
		if string.lower(other) == string.lower(name) then
			return i
		end
	end
	return nil
end

function filter.has(name)
	return position(name) ~= nil
end

-- Returns false if it's there already.
function filter.add(name)
	if position(name) then
		return false
	end
	local names = filter.names()
	table.insert(names, name)
	save(names)
	return true
end

-- Returns false if it isn't there.
function filter.remove(name)
	local i = position(name)
	if not i then
		return false
	end
	local names = filter.names()
	table.remove(names, i)
	save(names)
	return true
end

function filter.clear()
	save({})
end

-- Keeps the ones that are there.
function filter.add_defaults()
	for _, name in DEFAULTS do
		filter.add(name)
	end
end

function filter.valid(name)
	return name ~= "" and not string.find(name, SEPARATOR, 1, true)
end

function filter.matches(pattern, ...)
	for i = 1, select("#", ...) do
		local name = select(i, ...)
		if name and string.find(string.lower(name), pattern) then
			return true
		end
	end
	return false
end

-- Call with all the names of the monster. Any of them can be nil.
function filter.excludes(...)
	for _, entry in all() do
		if filter.matches(entry.pattern, ...) then
			return true
		end
	end
	return false
end

return filter
