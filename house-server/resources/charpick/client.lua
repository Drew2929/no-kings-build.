-- charpick v2 (2026-12-15): each player makes the character they play as, and it is remembered.
--   Chat: /char jason | lucia | beach | 0x<16 hex digits>   /char next   /char prev   /char clothes   /char forget
--   Controller: the R2 + Triangle menu's "Create character" rows tap F13-F19 (RegisterKeyMapping below).
-- The body change is VI:MP's own SetPlayerModel (on foot only), so the other players see it. The choice (body
-- and the clothes worn two seconds later) is kept on this machine (client KVP) and put back after each join.
local SELFTEST = false  -- true only in the test copy

local MODELS = {
    jason = '0xFBF1DAE41545B75D',  -- player_story000_01
    lucia = '0x6B13B6B43F959856',  -- player_story000_00
    beach = '0x32EDCFD0174003E8',  -- a_m_m_aa_bigshot_beachpop_mixed_high_00 (VI:MP's own stand-in body)
}

-- People the game itself put near the players, from the VI:MP logs of the host's sessions. No names: numbered.
-- Checked 2026-12-15 (test Z5people): each of these was made; 0x6C1530B04FACC889 was not and is left out.
local PEOPLE = {
    '0x2804EC5DF4CCB358', '0x2F357042A15FAD2D', '0x1EB9238F686A8FFC', '0xF531FC253EC0DCAA',
    '0xD955E0D015E02B62', '0x0972600D7E9EA1EC', '0x90672F82474E460F', '0x79B88D477D9BB0D3', '0xCCE78F4460AAE5DE',
    '0x984A14C449F3CDB2', '0x785067786233950A', '0x29579656FC2E790B', '0x1C0F8062993A5CE7',
}

local busy = false
local person = 0

local function say(text)
    print('charpick: ' .. text)
    TriggerEvent('chat:addMessage', 'charpick: ' .. text)
end

local function keyOf(value)  -- '0x' + 16 hex digits of a model key given as an integer
    return string.format('0x%016X', value)
end

local function currentModel()
    local ped = PlayerPedId()
    if ped == 0 then return nil end
    local ok, model = pcall(GetEntityModel, ped)
    if not ok or type(model) ~= 'number' then return nil end
    return keyOf(model)
end

-- Keeps what the player is now: the body, and the clothes VI:MP read from it (it reads once a second).
local function remember()
    Wait(2500)
    local model = currentModel()
    if not model then return end
    SetResourceKvp('model', model)
    local ok, items = pcall(GetPlayerOutfit)
    local parts = {}
    if ok and type(items) == 'table' then
        for _, it in ipairs(items) do
            if type(it) == 'table' and it.hash then parts[#parts + 1] = tostring(it.hash) end
        end
    end
    SetResourceKvp('outfit', table.concat(parts, ','))
    print(('charpick: remembered %s with %d clothing items'):format(model, #parts))
end

-- quiet: no chat line (used when the remembered character is put back).
local function change(name, quiet)
    name = tostring(name or ''):lower()
    local model = MODELS[name]
    if not model and name:match('^0x%x%x%x%x%x%x%x%x%x%x%x%x%x%x%x%x$') then model = name end
    if not model then say('type /char jason, /char lucia or /char beach'); return false end
    if busy then say('still changing, wait a moment'); return false end
    busy = true
    local deadline = GetGameTimer() + 15000
    while not SetPlayerModel(PlayerId(), model) do
        if GetGameTimer() > deadline then busy = false; say('could not start (get out of the car first)'); return false end
        Wait(250)
    end
    deadline = GetGameTimer() + 20000
    while GetPlayerModelChangeState() == 1 and GetGameTimer() < deadline do Wait(100) end
    local state = GetPlayerModelChangeState()
    busy = false
    if state == 2 then
        if not quiet then say('you are now ' .. name) end
        return true
    end
    say('the change did not finish (state ' .. tostring(state) .. ')')
    return false
end

local function pick(name)
    if change(name) then remember() end
end

local function step(dir)
    if busy then say('still changing, wait a moment'); return end
    for _ = 1, 3 do  -- at most three tries, so a run of bad ones cannot hold the player for a minute
        person = person + dir
        if person < 1 then person = #PEOPLE end
        if person > #PEOPLE then person = 1 end
        if change(PEOPLE[person]:lower(), true) then
            say(('person %d of %d'):format(person, #PEOPLE))
            remember()
            return
        end
    end
end

-- New clothes: the game picks clothes when it makes a body, so the same body is made again by way of another.
local function clothes()
    if busy then say('still changing, wait a moment'); return end
    local model = currentModel()
    if not model then return end
    if model:upper() == MODELS.jason:upper() or model:upper() == MODELS.lucia:upper() then
        say('Jason and Lucia wear their story clothes; pick a person first')
        return
    end
    local other = model:upper() == MODELS.beach:upper() and PEOPLE[1] or MODELS.beach
    if change(other:lower(), true) and change(model:lower(), true) then
        say('new clothes')
        remember()
    end
end

local function forget()
    DeleteResourceKvp('model')
    DeleteResourceKvp('outfit')
    say('forgotten: you start as your story character next time')
end

RegisterCommand('char', function(_, args)
    local what = tostring(args and args[1] or ''):lower()
    CreateThread(function()
        if what == 'next' then step(1)
        elseif what == 'prev' then step(-1)
        elseif what == 'clothes' then clothes()
        elseif what == 'forget' then forget()
        else pick(what) end
    end)
end, false)

local KEYS = {
    { 'char_jason', 'Become Jason', 'F13', function() pick('jason') end },
    { 'char_lucia', 'Become Lucia', 'F14', function() pick('lucia') end },
    { 'char_beach', 'Become the beach guy', 'F15', function() pick('beach') end },
    { 'char_next', 'Next person', 'F16', function() step(1) end },
    { 'char_prev', 'Previous person', 'F17', function() step(-1) end },
    { 'char_clothes', 'New clothes', 'F18', clothes },
    { 'char_forget', 'Forget my character', 'F19', forget },
}
for _, k in ipairs(KEYS) do
    RegisterCommand(k[1], function() CreateThread(k[4]) end, false)
    RegisterKeyMapping(k[1], k[2], 'keyboard', k[3])
end

-- After a join: once the world is up for eight seconds, the remembered body and clothes are put back.
local function restore()
    local since = nil
    while true do
        local ped = PlayerPedId()
        if ped ~= 0 and not GetIsLoadingScreenActive() and IsScreenFadedIn() then
            since = since or GetGameTimer()
            if GetGameTimer() - since > 8000 then break end
        else
            since = nil
        end
        Wait(250)
    end
    local model = GetResourceKvpString('model')
    if not model or model == '' then print('charpick: nothing remembered'); return false end
    local now = currentModel()
    if now and now:upper() ~= model:upper() then
        if not change(model:lower(), true) then print('charpick: the remembered body ' .. model .. ' could not be made'); return false end
    end
    local list = {}
    for h in tostring(GetResourceKvpString('outfit') or ''):gmatch('[^,]+') do
        local n = tonumber(h)
        if n then list[#list + 1] = n end
    end
    local dressed = 'no clothes kept'
    if #list > 0 then
        Wait(1500)
        local ok, done, why = pcall(SetPlayerOutfit, list)
        dressed = (ok and done) and (#list .. ' clothing items put on') or ('clothes not put on: ' .. tostring(ok and why or done))
    end
    print(('charpick: restored %s, %s'):format(model, dressed))
    return true
end

CreateThread(function()
    if SELFTEST then return end
    restore()
end)

if SELFTEST then
    -- Run 1 (nothing remembered): becomes person 2, new clothes, remembers. Run 2: the restore puts it back.
    CreateThread(function()
        local had = GetResourceKvpString('model')
        print('charpick selftest: remembered at start: ' .. tostring(had))
        if had and had ~= '' then
            print('charpick selftest: restore -> ' .. tostring(restore()) .. ', body now ' .. tostring(currentModel()))
            Wait(5000)
            forget()
            return
        end
        Wait(40000)
        step(1); step(1)
        print('charpick selftest: body after two steps ' .. tostring(currentModel()))
        Wait(3000)
        clothes()
        print('charpick selftest: body after new clothes ' .. tostring(currentModel()) .. ', kept ' .. tostring(GetResourceKvpString('model')))
    end)
end
