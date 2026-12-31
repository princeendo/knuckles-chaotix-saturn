-- Plays a pad recording in MAME's 32X and saves work RAM at the end of every main-loop pass, like tools/trace.sh. Run by tools/mame.py.
local route, from, to, shift = os.getenv("ROUTE"), tonumber(os.getenv("FROM")), tonumber(os.getenv("TO")), tonumber(os.getenv("SHIFT"))
local names = {[1] = "B", [2] = "A", [8] = "Start", [0x10] = "Up", [0x20] = "Down", [0x40] = "Left", [0x80] = "Right", [0x100] = "C"}
-- POKE="first-last:address=value ..." forces bytes of work RAM before a frame, as in tools/trace.sh.
local pokes = {}
for a, b, at, value in (os.getenv("POKE") or ""):gmatch("(%d+)-(%d+):(%x+)=(%x+)") do
    pokes[#pokes + 1] = {tonumber(a), tonumber(b), 0xff0000 | tonumber(at, 16) & 0xffff, tonumber(value, 16)}
end
local machine, frame, masks, pads = manager.machine, 0, {}, {}
for line in io.lines(route) do
    local at, one, two = line:match("^(%d+) (%x+) ?(%x*)")
    if at then masks[tonumber(at)] = {tonumber(one, 16), tonumber(two, 16) or 0} end
end
for player = 1, 2 do
    pads[player] = {}
    for _, field in pairs(machine.ioport.ports[":ctrl" .. player .. ":mdpad:PAD"].fields) do
        for bit, name in pairs(names) do if field.name == "P" .. player .. " " .. name then pads[player][bit] = field end end
    end
end
local space = machine.devices[":maincpu"].spaces["program"]
local ram, mid, events, dumped = io.open("ram.raw", "wb"), io.open("mid.raw", "wb"), io.open("events.csv", "w"), 0
events:write("frame,kind,cpu,pc,addr,value,size\n")
-- 0xFFFFD1 bit 7 is cleared when a pass is complete.
taps = {space:install_write_tap(0xffffd0, 0xffffd1, "pass", function(at, data, mask)
    if mask & 0xff ~= 0 and data & 0x80 == 0 and frame >= from and frame < to then
        ram:write(string.pack("<I4", frame), space:read_range(0xff0000, 0xffffff, 8))
        dumped = dumped + 1
    end
end), space:install_write_tap(0xfffec2, 0xfffec3, "mid", function(at, data, mask)
    -- Cleared after the players moved and before stage objects can push them, as in tools/capture.c.
    -- Clearing all of RAM writes words, which are not the marker.
    if mask == 0xff and dumped > 0 and frame >= from and frame < to then
        mid:write(string.pack("<I4", dumped - 1), space:read_range(0xff0000, 0xffffff, 8))
    end
end), space:install_write_tap(0xa01c0a, 0xa01c0d, "sound", function(at, data, mask)
    for low = 0, 1 do
        local shift = 8 * (1 - low)
        if mask >> shift & 0xff ~= 0 and at + low <= 0xa01c0c then
            events:write(string.format("%d,w,0,0,%x,%x,1\n", frame, at + low, data >> shift & 0xff))
        end
    end
end)}
done = emu.add_machine_frame_notifier(function()
    frame = frame + 1
    local now = masks[frame - shift]
    if now then for player = 1, 2 do for bit, field in pairs(pads[player]) do field:set_value(now[player] & bit ~= 0 and 1 or 0) end end end
    for _, p in ipairs(pokes) do if p[1] <= frame and frame <= p[2] then space:write_u8(p[3], p[4]) end end
    if frame == to then ram:close() mid:close() events:close() machine:exit() end
end)
