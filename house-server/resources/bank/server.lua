-- bank: cash and rank per player, kept in the server's own store (vimp.db) under the player's name.
--   /money            what you have and your rank
--   /pay ID AMOUNT    give cash to another player (ID as the player list shows it)
-- Other resources pay a player with:  TriggerEvent('bank:add', playerId, cash, xp, 'why')
-- Cash: a paycheck while you are online; jobs; a hospital bill when you die. XP only goes up.

local PAY_EVERY_S, PAY_CASH, PAY_XP = 300, 250, 50
local START_CASH, HOSPITAL = 5000, 200

local function key(id)
  local who = GetPlayerIdentifierByType(id, 'vimp') or GetPlayerIdentifier(id, 0)
  return who and tostring(who) or nil
end

local function rankOf(xp)  -- rank 1 at 0 xp; each rank costs 100 more than the one before (100, 200, 300 ...)
  local rank, need = 1, 100
  while xp >= need do xp = xp - need; rank = rank + 1; need = need + 100 end
  return rank, xp, need
end

local function read(id)
  local k = key(id); if not k then return nil end
  local cash = GetResourceKvpInt('cash:' .. k)
  local xp = GetResourceKvpInt('xp:' .. k)
  if GetResourceKvpString('seen:' .. k) == nil then
    cash, xp = START_CASH, 0
    SetResourceKvp('seen:' .. k, '1'); SetResourceKvpInt('cash:' .. k, cash); SetResourceKvpInt('xp:' .. k, xp)
  end
  return k, cash or 0, xp or 0
end

local function tell(id, text) TriggerClientEvent('chat:addMessage', tonumber(id), text) end

local function show(id, k, cash, xp)
  local rank = rankOf(xp)
  local st = Player(tonumber(id)).state
  st.cash = cash; st.rank = rank; st.xp = xp
end

local function add(id, cash, xp, why)
  id = tonumber(id); if not id then return end
  local k, have, hadXp = read(id); if not k then return end
  local before = rankOf(hadXp)
  have = math.max(0, have + (tonumber(cash) or 0)); hadXp = hadXp + math.max(0, tonumber(xp) or 0)
  SetResourceKvpInt('cash:' .. k, have); SetResourceKvpInt('xp:' .. k, hadXp)
  show(id, k, have, hadXp)
  local rank = rankOf(hadXp)
  if why then tell(id, ('%s: %s$%d  (you have $%d)'):format(why, (tonumber(cash) or 0) < 0 and '-' or '+', math.abs(tonumber(cash) or 0), have)) end
  if rank > before then
    tell(id, ('RANK UP: you are now rank %d'):format(rank))
    print(('bank: %s reached rank %d'):format(k, rank))
  end
  print(('bank: %s %+d cash %+d xp (%s) -> $%d, xp %d'):format(k, tonumber(cash) or 0, tonumber(xp) or 0, tostring(why), have, hadXp))
end

AddEventHandler('bank:add', function(id, cash, xp, why) add(id, cash, xp, why) end)

AddEventHandler('playerJoining', function()
  local id = source
  local k, cash, xp = read(id); if not k then return end
  show(id, k, cash, xp)
  local rank, into, need = rankOf(xp)
  tell(id, ('Welcome back. Cash $%d, rank %d (%d of %d to the next). /money shows this again.'):format(cash, rank, into, need))
  print(('bank: %s joined with $%d, xp %d (rank %d)'):format(k, cash, xp, rank))
end)

RegisterNetEvent('bank:died')
AddEventHandler('bank:died', function()
  local id = source
  local _, cash = read(id)
  if cash and cash > 0 then add(id, -math.min(HOSPITAL, cash), 0, 'Hospital bill') end
end)

RegisterCommand('money', function(source)
  if source == 0 then return end
  local k, cash, xp = read(source); if not k then return end
  local rank, into, need = rankOf(xp)
  tell(source, ('Cash $%d, rank %d (%d of %d xp to the next)'):format(cash, rank, into, need))
end, false)

RegisterCommand('pay', function(source, args)
  if source == 0 then return end
  local to, amount = tonumber(args[1]), math.floor(tonumber(args[2]) or 0)
  if not to or amount <= 0 or not GetPlayerName(to) then tell(source, 'Use: /pay ID AMOUNT'); return end
  local _, cash = read(source)
  if not cash or cash < amount then tell(source, 'You do not have that much.'); return end
  add(source, -amount, 0, 'You paid ' .. tostring(GetPlayerName(to)))
  add(to, amount, 0, tostring(GetPlayerName(source)) .. ' paid you')
end, false)

CreateThread(function()
  while true do
    Wait(PAY_EVERY_S * 1000)
    for _, id in ipairs(GetPlayers()) do add(id, PAY_CASH, PAY_XP, 'Paycheck') end
  end
end)
