-- bank (client): tells the server when you die (the hospital bill). Everything else is the server's.
CreateThread(function()
  local wasDead = false
  while true do
    Wait(1000)
    local dead = IsPlayerDead(PlayerId())
    if dead and not wasDead then TriggerServerEvent('bank:died') end
    wasDead = dead
  end
end)
