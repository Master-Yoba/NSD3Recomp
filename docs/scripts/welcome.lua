-- Says hello when a game starts, with the hero's level and where they are.

function OnGameStart()
  local hero = d3.hero()
  if hero then
    local level = d3.level(hero)
    local paragon = d3.paragon(hero)
    local where = d3.world(hero)
    d3.message("Welcome back! Level " .. level .. ", paragon " .. paragon .. ", in " .. where)
  end
end

function OnHeroJoin(hero)
  -- Fires for every hero, including the first one as the game starts.
  print("hero joined: " .. d3.name(hero) .. " at level " .. d3.level(hero))
end
