-- Extra gold for every kill: more for champions, rares and bosses, more on higher difficulties.

local BASE = 25          -- gold for a normal monster
local ELITE_TIMES = 10   -- champions, rares and uniques give this many times more
local BOSS_TIMES = 50

function OnKill(monster, killer)
  if not (killer and d3.is_hero(killer)) then
    return
  end
  local gold = BASE
  if monster.rarity == "boss" then
    gold = gold * BOSS_TIMES
  elseif monster.elite then
    gold = gold * ELITE_TIMES
  end
  -- d3.difficulty() is 0 on Normal and goes up one per difficulty (Torment 1 is 4).
  gold = math.floor(gold * (1 + d3.difficulty() * 0.5))
  d3.add_gold(killer, gold)
  if monster.elite then
    d3.message("+" .. gold .. " gold for " .. monster.name)
  end
end
