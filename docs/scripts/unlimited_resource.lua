-- Keeps every hero's Fury, Mana, Spirit and the rest full (the same as the Unlimited resource row).

function OnUpdate(seconds)
  for _, hero in ipairs(d3.heroes()) do
    for which = 1, 2 do                     -- 2 is the second pool (a Demon Hunter's Discipline)
      local now, most = d3.resource(hero, which)
      if now and most and now < most then
        d3.set_resource(hero, most, which)
      end
    end
  end
end
