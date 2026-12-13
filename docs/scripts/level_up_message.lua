-- Cheers each level and paragon level, and gives a stack of health potions every 10 levels.

function OnLevelUp(hero, level)
  d3.message("Level " .. level .. "!")
  if level % 10 == 0 then
    local given = d3.give_item(hero, "HealthPotionBottomless", 1)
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
