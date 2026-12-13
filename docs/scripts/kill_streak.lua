-- Kill streaks: kills close together build a streak; a big one gives bonus experience.

local WINDOW = 4          -- seconds allowed between kills
local streak = {}         -- per hero: { count, last }

local NAMES = { [10] = "Killing spree", [25] = "Massacre", [50] = "Rampage", [100] = "Annihilation" }

function OnKill(monster, killer)
  if not (killer and d3.is_hero(killer)) then
    return
  end
  local now = d3.time()
  local s = streak[killer]
  if not s or now - s.last > WINDOW then
    s = { count = 0, last = now }
    streak[killer] = s
  end
  s.count = s.count + 1
  s.last = now
  if NAMES[s.count] then
    local bonus = s.count * 100 * math.max(1, d3.level(killer))
    d3.add_xp(killer, bonus)
    d3.message(NAMES[s.count] .. "! " .. s.count .. " kills, +" .. bonus .. " experience")
  end
end

function OnSecond()
  -- Tell the hero how a long streak ended.
  local now = d3.time()
  for hero, s in pairs(streak) do
    if now - s.last > WINDOW then
      if s.count >= 10 then
        d3.message("Streak over: " .. s.count .. " kills")
      end
      streak[hero] = nil
    end
  end
end

function OnGameStart()
  streak = {}
end
