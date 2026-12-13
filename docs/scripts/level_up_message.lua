-- Cheers each level and every 100th paragon level, and gives a Bottomless Potion of the Diamond every 10 levels.

function OnLevelUp(hero, level)
  d3.message("Level " .. level .. "!")
  if level % 10 == 0 then
    local given = d3.give_item(hero, "HealthPotionLegendary_02", 1)
    if given == 0 then
      print("no item by that name in this copy's data")
    end
  end
end

function OnParagonUp(hero, paragon)
  if paragon % 100 == 0 then
    d3.message("Paragon " .. paragon .. ". Nice.", 6)
  end
end
