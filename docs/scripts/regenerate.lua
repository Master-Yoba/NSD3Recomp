-- Out of a fight (no monster within 40 feet for 5 seconds), heroes heal 5% of their life a second.

local QUIET = 5      -- seconds without a monster near
local RATE = 0.05    -- of the most life, each second
local calm = {}      -- per hero: seconds without a monster near

function OnSecond()
  for _, hero in ipairs(d3.heroes()) do
    if d3.is_alive(hero) then
      if #d3.monsters_near(hero, 40) > 0 then
        calm[hero] = 0
      else
        calm[hero] = (calm[hero] or 0) + 1
        local life, most = d3.health(hero)
        if calm[hero] >= QUIET and life < most then
          d3.set_health(hero, life + most * RATE)
        end
      end
    end
  end
end
