-- Run by check_psx.py in PCSX-Redux, without a window. At each picture it writes some memory to a file; it
-- presses buttons, and ends. A step of the game can take more than one picture: the last one with the
-- same number of the step is the one where the game is done with it and waits (psx_steps.py).
-- PSX_AT      what to write: "address:size,..."        PSX_OUT      to which file
-- PSX_PICTURES after how many pictures to end
-- PSX_BUTTONS "from-to:BUTTON,..." in steps, counted by PSX_COUNTER, the address of the game's own counter
-- PSX_POKE    "picture:address=byte,..."               PSX_SHOT     a file for the last picture
-- PSX_SHOTS   "every": one after that many pictures too, to PSX_SHOT.1, .2, ...
-- PSX_FILM    "first:last" game steps (exclusive end). Write player and camera positions for each shot.
local first, last = (os.getenv('PSX_FILM') or ''):match('^(%d+):(%d+)$')
first, last = tonumber(first), tonumber(last)
local ffi = require('ffi')
local mem = PCSX.getMemPtr()
local pad = PCSX.SIO0.slots[1].pads[1]
local out = assert(io.open(os.getenv('PSX_OUT'), 'wb'))
local counter = bit.band(tonumber(os.getenv('PSX_COUNTER')), 0x1fffff)
local step, seen = 0, 0
local pictures = tonumber(os.getenv('PSX_PICTURES'))
local buttons, areas, pokes, picture = {}, {}, {}, 0
for from, to, name in (os.getenv('PSX_BUTTONS') or ''):gmatch('(%d+)-(%d+):(%w+)') do
    buttons[#buttons + 1] = { tonumber(from), tonumber(to), PCSX.CONSTS.PAD.BUTTON[name] }
end
for at, size in os.getenv('PSX_AT'):gmatch('(%w+):(%w+)') do
    areas[#areas + 1] = { bit.band(tonumber(at), 0x1fffff), tonumber(size) }
end
for at, address, value in (os.getenv('PSX_POKE') or ''):gmatch('(%d+):(%w+)=(%w+)') do
    pokes[#pokes + 1] = { tonumber(at), bit.band(tonumber(address), 0x1fffff), tonumber(value) }
end
local function shoot(name)
    local shot = PCSX.GPU.takeScreenShot()
    local f = Support.File.open(name, 'TRUNCATE')
    f:writeMoveSlice(shot.data)
    f:close()
    print('shot ' .. tostring(shot.width) .. ' ' .. tostring(shot.height) .. ' ' .. tostring(shot.bpp))
end
local every, shots = tonumber(os.getenv('PSX_SHOTS') or '0'), 0
local function finish(code)
    if not out then return end
    out:close()
    out = nil
    print('pictures ' .. picture)
    if os.getenv('PSX_SHOT') then shoot(os.getenv('PSX_SHOT')) end
    PCSX.quit(code)
end
listener = PCSX.Events.createEventListener('GPU::Vsync', function()       -- a global, or it is collected
    picture = picture + 1
    local now = mem[counter] + mem[counter + 1] * 256
    if now ~= seen then                                 -- after a death it starts again
        local before = step
        step, seen = step + (now > seen and now - seen or now), now
        for _, b in ipairs(buttons) do
            if before < b[1] and b[1] <= step then pad.setOverride(b[3]) end
            if before < b[2] and b[2] <= step then pad.clearOverride(b[3]) end
        end
    end
    for _, p in ipairs(pokes) do if picture == p[1] then mem[p[2]] = p[3] end end
    if first and out then
        if now >= last then return finish(0) end
        if now >= first then
            local state = counter - 0x10c
            local player = bit.band(ffi.cast('uint32_t*', mem + state + 0x30)[0], 0x1fffff)
            if player == 0 or player > 0x200000 - 0x6c then return finish(1) end
            shoot(os.getenv('PSX_SHOT') .. '.' .. now)
            out:write(ffi.string(mem + counter, 4), ffi.string(mem + player + 0x68, 4), ffi.string(mem + state + 0x44, 4))
        end
    elseif out then for _, a in ipairs(areas) do out:write(ffi.string(mem + a[1], a[2])) end end
    if every > 0 and picture % every == 0 then
        shots = shots + 1
        shoot(os.getenv('PSX_SHOT') .. '.' .. shots)
    end
    if picture == pictures then finish(0) end
end)
