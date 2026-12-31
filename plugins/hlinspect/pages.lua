-- What's in the tabs of the menu.
-- Licensed under the GNU GPL version 3, like the rest of this plugin. See LICENSE.txt.

local filter = require("filter")
local flags = require("flags")
local game = require("game")
local menu = require("menu")
local TASKS = require("tasks")

local pages = {}

local DEAD = { [0] = "none", "died while playing", "all" }

local function on_off(value)
	return if value then "on" else "off", if value then menu.GREEN else menu.GRAY
end

local function switch(text, value, click)
	local shown, color = on_off(value)
	return { text = text, value = shown, value_color = color, click = click }
end

local function variable(text, cvar)
	return switch(text, cvar:bool(), function()
		cvar:set(if cvar:bool() then "0" else "1")
	end)
end

local function header(text)
	return { text = text, header = true }
end

local function note(text)
	return { text = text, color = menu.GRAY }
end

-- The selected monster. In the game that's the entity, because its number can later belong to another one.
local selected

local function is_selected(one)
	if not selected then
		return false
	end
	if one.monster then
		return selected.id == one.monster.id
	end
	return selected.entity ~= nil and selected.entity.valid and one.index == selected.index
end

-- For showing it in the level. The host has these functions and tables:
--   vars: variables by their short name.
--   monsters(): all monsters, with index, label, names, and monster from a demo or entity.
--   thinking(one): the monster with everything that's known about it.
--   tracked(one), track(one, on), name(one), rename(one, name).
--   radius_all(), set_radius_all(on).
--   problem(): why there are no monsters, or nil.
function pages.selected(host)
	if not selected then
		return nil
	end
	for _, one in host.monsters() do
		if is_selected(one) then
			return one
		end
	end
	return nil
end

local function squad_rows(rows, host, all, one, monster)
	local leader = monster.leader
	if not leader then
		return
	end
	local members = {}
	for _, other in all do
		if host.leader(other) == leader then
			table.insert(members, other)
		end
	end
	table.insert(rows, header(`Squad of {#members}`))
	for _, other in members do
		table.insert(rows, {
			text = `{other.index}: {other.label}`,
			value = if other.index == leader then "leader" else nil,
			value_color = menu.ORANGE,
			color = if other.index == one.index then menu.ORANGE else menu.WHITE,
			click = function()
				pages.select(other)
			end,
		})
	end
end

local function details(host, all, one)
	local rows = { header(`{one.index}: {one.label}`) }
	local function fact(text, value)
		table.insert(rows, { text = text, value = value })
	end

	local tracked = host.tracked(one)
	table.insert(rows, switch("Always show its text", tracked, function()
		host.track(one, not tracked)
	end))
	local typed = menu.typed()
	local name = host.name(one)
	table.insert(rows, {
		text = "Name",
		value = if typed then typed .. "_" else name or "click to type",
		value_color = if typed then menu.ORANGE elseif name then menu.WHITE else menu.GRAY,
		click = function()
			menu.type(name or "", function(text)
				host.rename(one, text)
			end)
		end,
	})
	local classname = one.names[3]
	local left_out = filter.has(classname)
	table.insert(rows, switch("Leave out this type", left_out, function()
		if left_out then
			filter.remove(classname)
		else
			filter.add(classname)
		end
	end))

	local monster = host.thinking(one)
	if not monster then
		return rows
	end
	table.insert(rows, header("What it's doing"))
	if monster.state then
		fact("State", game.STATES[monster.state] or tostring(monster.state))
	end
	if monster.nihilanth then
		fact("Level", tostring(monster.nihilanth.level))
		fact("Irritation", tostring(monster.nihilanth.irritation))
		fact("Spheres", tostring(monster.nihilanth.spheres))
	else
		if monster.schedule then
			fact("Schedule", monster.schedule)
		end
		if monster.task then
			fact("Task", `{TASKS[monster.task + 1] or "#" .. monster.task} ({string.format("%g", monster.task_data or 0)})`)
		end
	end
	if monster.interruptible ~= nil then
		fact("Its script can be interrupted", if monster.interruptible then "yes" else "no")
	end
	if monster.pvs ~= nil then
		fact("In PVS", if monster.pvs then "yes" else "no")
	end
	fact("Position", string.format("%.1f %.1f %.1f", monster.origin.x, monster.origin.y, monster.origin.z))
	if monster.targetname then
		fact("Name in the map", monster.targetname)
	end

	squad_rows(rows, host, all, one, monster)

	if monster.spawnflags then
		table.insert(rows, header(`Spawn flags: {monster.spawnflags}`))
		local names = flags.names(monster.classname, monster.spawnflags)
		for _, flag in names do
			fact(flag.name, tostring(flag.value))
		end
		if #names == 0 then
			table.insert(rows, note("None"))
		end
	end
	return rows
end

function pages.select(one)
	selected = if one.monster then { id = one.monster.id } else { entity = one.entity, index = one.index }
	menu.scroll_to_top(2)
end

local function monsters_tab(host)
	local problem = host.problem()
	if problem then
		return { { header("Monsters"), note(problem) } }
	end
	local all = host.monsters()
	local list = { header(`Monsters here: {#all}`) }
	local chosen
	for _, one in all do
		local this = is_selected(one)
		if this then
			chosen = one
		end
		local state = host.state(one)
		table.insert(list, {
			text = `{one.index}: {one.label}`,
			value = if state then game.STATES[state] or tostring(state) else nil,
			value_color = menu.GRAY,
			color = if filter.excludes(table.unpack(one.names)) then menu.GRAY else menu.WHITE,
			selected = this,
			click = function()
				pages.select(one)
			end,
		})
	end
	return { list, if chosen then details(host, all, chosen) else { header("Details"), note("Click a monster in the list.") } }
end

local function show_tab(host)
	local vars = host.vars
	local radius_all = host.radius_all()
	local dead = math.clamp(vars.dead:int(), 0, 2)
	return {
		{
			header("Monsters"),
			variable("Text next to all monsters", vars.track_all),
			variable("Spawn flags in the text", vars.spawnflags),
			{ text = "Dead monsters", value = DEAD[dead], click = function()
				vars.dead:set(tostring((dead + 1) % 3))
			end },
			variable("Squads and their leaders", vars.squads),
			variable("Routes", vars.routes),
			variable("Boxes", vars.bbox),
			header("Sounds"),
			variable("Sounds that monsters can hear", vars.sounds),
			variable("How far the sounds are heard", vars.sound_range),
			variable("Lines to the sound a monster hears", vars.sound_links),
		},
		{
			header("Scripted sequences"),
			variable("Scripted sequences", vars.cine),
			variable("Lines to their monsters", vars.cine_possess),
			switch("Radius of all of them", radius_all, function()
				host.set_radius_all(not radius_all)
			end),
			header("Nodes"),
			variable("Node graph", vars.nodes),
			variable("Links between the nodes", vars.node_links),
			variable("Nodes for Gonarch", vars.bigmomma),
			header("Everything"),
			variable("Hide everything", vars.hide),
			variable("Save the data in demos", vars.demo),
		},
	}
end

local function filters_tab()
	local rows = { header("Left out. Click one to show it again.") }
	local names = filter.names()
	for _, name in names do
		table.insert(rows, { text = name, value = "remove", value_color = menu.GRAY, click = function()
			filter.remove(name)
		end })
	end
	if #names == 0 then
		table.insert(rows, note("Nothing"))
	end
	return {
		rows,
		{
			header("Change the filters"),
			{ text = "Add the ones that are there at first", click = filter.add_defaults },
			{ text = "Remove all", click = filter.clear },
			note("To leave out a type, use the tab Monsters."),
			note("For names and *, use hli_npc_track_exclude."),
		},
	}
end

function pages.add(host)
	menu.add_tab("Monsters", function()
		return monsters_tab(host)
	end)
	menu.add_tab("Show", function()
		return show_tab(host)
	end)
	menu.add_tab("Filters", filters_tab)
end

function pages.forget()
	selected = nil
	menu.scroll_to_top(1)
	menu.scroll_to_top(2)
end

return pages
