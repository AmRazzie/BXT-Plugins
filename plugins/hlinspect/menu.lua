-- The window of the menu: tabs, lists, the mouse and typing. It doesn't know what's in the tabs, which is in pages.lua.
-- Licensed under the GNU GPL version 3, like the rest of this plugin. See LICENSE.txt.

local WHITE, GRAY = { 242, 242, 242 }, { 150, 150, 150 }
local ORANGE, GREEN = { 255, 176, 26 }, { 110, 220, 110 }
local GAP = 8
local BAR = 5 -- Width of the bar next to long lists.
local MOST_LETTERS = 40
local WHEEL_ROWS = 3

local menu = { WHITE = WHITE, GRAY = GRAY, ORANGE = ORANGE, GREEN = GREEN }

local open = false
local tabs = {} -- With a name and a function that returns one or two lists.
local tab = 1
local x, y -- Nil until the menu has been opened for the first time.
local width, height = 0, 0
local drag_x, drag_y -- Where the title was grabbed.
local areas = {} -- What the mouse can use, from the last time the menu was drawn.
local scrolls = {} -- The first row of every list, by tab and column.
local typing -- Text, and the function that gets it.
local shift = false

local function forget_input()
	drag_x, typing, shift = nil, nil, false
	areas = {}
end

function menu.is_open()
	return open
end

function menu.close()
	if open then
		open = false
		forget_input()
		bxt.mouse.hide()
	end
end

function menu.toggle()
	if open then
		menu.close()
		return
	end
	if bxt.api < 10 then
		bxt.print("The menu needs a Bunnymod XT library with plugin API 10. The commands and variables work without it.")
		return
	end
	local shown, reason = bxt.mouse.show()
	if shown then
		forget_input()
		open = true
	else
		bxt.print(`The menu can't be opened: {reason}.`)
	end
end

-- The function is called every time the menu is drawn, and returns one or two lists. A list has rows, which are tables with:
-- text, value (on the right), color, value_color, header, selected, and click (a function).
function menu.add_tab(name, lists)
	table.insert(tabs, { name = name, lists = lists })
end

function menu.type(text, done)
	typing = { text = text, done = done }
end

function menu.typed()
	return if typing then typing.text else nil
end

-- Goes to the top of the first or second list of every tab.
function menu.scroll_to_top(column)
	for i in tabs do
		scrolls[`{i} {column}`] = nil
	end
end

-- Whether the menu is in front of this part of the screen.
function menu.covers(left, top, right, bottom)
	return open and x ~= nil and left < x + width and right > x and top < y + height and bottom > y
end

-- Input.

local function pointed(kind)
	local mouse_x, mouse_y = bxt.mouse.position()
	if not mouse_x then
		return nil
	end
	for i = #areas, 1, -1 do
		local area = areas[i]
		if area[kind] and mouse_x >= area.x and mouse_x < area.x + area.width
			and mouse_y >= area.y and mouse_y < area.y + area.height then
			return area
		end
	end
	return nil
end

local function type_key(key)
	if key == "enter" or key == "kp_enter" then
		local done = typing
		typing = nil
		done.done(done.text)
	elseif key == "escape" then
		typing = nil
	elseif key == "backspace" then
		typing.text = string.sub(typing.text, 1, -2)
	elseif #typing.text < MOST_LETTERS then
		if key == "space" then
			typing.text ..= " "
		elseif #key == 1 and string.find(key, "[%w%-_%.]") then
			typing.text ..= if shift then string.upper(key) else key
		end
	end
end

local function on_key(key, down)
	if not open then
		return false
	end
	if key == "shift" then
		shift = down
	end
	if key == "mouse1" then
		drag_x = nil
		local area = down and pointed("click")
		if down then
			-- A click somewhere else cancels typing.
			typing = nil
		end
		if area then
			area.click()
		end
		return true
	end
	if down and (key == "mwheelup" or key == "mwheeldown") then
		local area = pointed("scroll")
		if area then
			area.scroll(if key == "mwheelup" then -WHEEL_ROWS else WHEEL_ROWS)
		end
		return true
	end
	if typing and down then
		type_key(key)
		return true
	end
	-- The player can walk while the menu is open.
	return false
end

if bxt.api >= 10 then
	bxt.on("key", on_key)
	bxt.on("mouse_lost", function()
		open = false
		forget_input()
	end)
end

-- Drawing.

local function fit(hud, text, room)
	if hud:text_width(text) <= room then
		return text
	end
	local low, high = 0, #text
	while low < high do
		local middle = (low + high + 1) // 2
		if hud:text_width(string.sub(text, 1, middle) .. "...") <= room then
			low = middle
		else
			high = middle - 1
		end
	end
	return string.sub(text, 1, low) .. "..."
end

local function write(hud, at_x, at_y, text, color)
	hud:text(at_x, at_y, text, color[1], color[2], color[3])
end

local function draw_row(hud, row, left, top, room, line)
	if row.header then
		hud:fill(left, top + 2, room, line - 3, 255, 176, 26, 50)
	elseif row.selected then
		hud:fill(left, top, room, line - 1, 255, 160, 0, 70)
	end
	if row.click then
		local area = { x = left, y = top, width = room, height = line, click = row.click }
		table.insert(areas, area)
		if pointed("click") == area then
			hud:fill(left, top, room, line - 1, 255, 255, 255, 35)
		end
	end

	local text_y = top + 2
	local text_room = room - GAP
	if row.value then
		-- The name on the left is more important, but the value gets at least a half.
		local name_width = hud:text_width(row.text)
		local value = fit(hud, row.value, math.max(room - name_width - GAP * 2, room / 2 - GAP))
		local value_width = hud:text_width(value)
		write(hud, math.floor(left + room - value_width - GAP / 2), text_y, value, row.value_color or WHITE)
		text_room -= value_width + GAP
	end
	write(hud, left + GAP // 2, text_y, fit(hud, row.text, text_room), row.color or (if row.header then ORANGE else WHITE))
end

local function draw_list(hud, id, rows, left, top, room, count, line)
	local last = math.max(#rows - count, 0)
	local first = math.clamp(scrolls[id] or 0, 0, last)
	scrolls[id] = first
	if last > 0 then
		room -= BAR + 3
		local whole = count * line
		local size = math.max(whole * count // #rows, 8)
		hud:fill(left + room + 3, top, BAR, whole, 255, 255, 255, 20)
		hud:fill(left + room + 3, top + (whole - size) * first // last, BAR, size, 255, 176, 26, 160)
	end
	table.insert(areas, { x = left, y = top, width = room, height = count * line, scroll = function(rows_down)
		scrolls[id] = math.clamp(first + rows_down, 0, last)
	end })
	for i = 1, math.min(count, #rows) do
		draw_row(hud, rows[first + i], left, top + (i - 1) * line, room, line)
	end
end

function menu.draw(hud)
	if not open then
		return
	end
	local mouse_x, mouse_y = bxt.mouse.position()
	if not mouse_x then
		return
	end

	local line = hud.line_height + 4
	width = math.min(math.clamp(hud.width * 0.55 // 1, 560, 900), hud.width)
	local count = math.clamp((hud.height * 0.6) // line, 8, 22)
	height = math.min((count + 2) * line + GAP * 3, hud.height)
	if drag_x then
		x, y = mouse_x - drag_x, mouse_y - drag_y
	end
	-- The size of the screen can also change.
	x = math.clamp(x or 20, 0, hud.width - width)
	y = math.clamp(y or (hud.height - height) // 2, 0, hud.height - height)

	areas = {}
	hud:fill(x, y, width, height, 13, 13, 15, 225)
	hud:fill(x, y, width, line, 255, 160, 0, 70)
	write(hud, x + GAP, y + 2, "hlinspect", WHITE)
	table.insert(areas, { x = x, y = y, width = width, height = line, click = function()
		local now_x, now_y = bxt.mouse.position()
		drag_x, drag_y = now_x - x, now_y - y
	end })
	local close_width = hud:text_width("Close") + GAP * 2
	draw_row(hud, { text = "Close", click = menu.close }, x + width - close_width, y, close_width, line)

	local tab_x, tab_y = x + GAP, y + line + GAP // 2
	for i, one in tabs do
		local tab_width = hud:text_width(one.name) + GAP
		hud:fill(tab_x, tab_y, tab_width, line - 1, 255, 255, 255, 20)
		draw_row(hud, { text = one.name, selected = i == tab, color = if i == tab then ORANGE else WHITE, click = function()
			tab = i
		end }, tab_x, tab_y, tab_width, line)
		tab_x += tab_width + GAP // 2
	end

	local lists = tabs[tab].lists()
	local top = tab_y + line + GAP
	local room = (width - GAP * (#lists + 1)) // #lists
	for i, rows in lists do
		draw_list(hud, `{tab} {i}`, rows, x + GAP + (i - 1) * (room + GAP), top, room, count, line)
	end
end

return menu
