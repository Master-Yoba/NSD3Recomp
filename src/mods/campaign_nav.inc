// Route planning for the offline campaign test, on the client's own walkable floor
// (the scenes it has been sent). It only chooses where to push the stick: the hero
// still walks, and doors, monsters and props still stop it.
#include "X/Common/SceneCommon.h"
#include "X/Common/Definitions/SceneDefinition.h"
#include "X/Common/Nav/NavZone.h"
#include <algorithm>
#include <cmath>
#include <queue>
#include <vector>

namespace CampaignNav {

const float kStep = 2.5f;  // the floor's own square
const int kUnset = -1;

struct Spot { float x, y; };

struct Map {
    SWorldID world = -1;
    size_t scenes = 0;  // which ones are loaded
    int left = 0, bottom = 0, w = 0, h = 0;  // in squares
    std::vector<float> floor;                // height, NAN where nobody can walk
    std::vector<float> slope;                // how far it rises and falls about that height
    std::vector<unsigned char> seen, edge;
    std::vector<float> dist;
    std::vector<int> from;
    struct Block { float x, y, r; int64_t until; };
    std::vector<Block> blocks;
    // A gate that stayed shut: nobody crosses the strip in front of (x, y), across (dx, dy).
    struct Gate { float x, y, dx, dy; int64_t until; };
    std::vector<Gate> bumps, gates;
    Spot aim{0, 0};  // the unexplored floor being walked to

    int At(float x, float y) const
    {
        const int i = int(std::floor(x / kStep)) - left, j = int(std::floor(y / kStep)) - bottom;
        return i < 0 || j < 0 || i >= w || j >= h ? -1 : j * w + i;
    }
    Spot Center(int c) const { return {(c % w + left + .5f) * kStep, (c / w + bottom + .5f) * kStep}; }
    // Too high a step between two squares, allowing for the slope of each.
    bool Ledge(int a, int b) const { return std::fabs(floor[a] - floor[b]) > 6 + slope[a] + slope[b]; }
    bool Open(int c) const { return c >= 0 && !std::isnan(floor[c]); }

    void Paint(const NavZoneInstance &zone, bool child)
    {
        ScopedNavZoneDefLock lock(&zone);  // loads the floor's definition while we read it
        const auto *def = zone.GetZoneDef();
        if (!def || !def->uNavCellCount) return;
        const auto &o = zone.wpWorldMin3d;
        auto each = [&](float x0, float y0, float x1, float y1, float z, float rise) {
            const int i0 = std::max(0, int(std::lround(x0 / kStep)) - left), i1 = std::min(w, int(std::lround(x1 / kStep)) - left);
            const int j0 = std::max(0, int(std::lround(y0 / kStep)) - bottom), j1 = std::min(h, int(std::lround(y1 / kStep)) - bottom);
            for (int j = j0; j < j1; ++j)
                for (int i = i0; i < i1; ++i) { floor[j * w + i] = z; slope[j * w + i] = rise; }
        };
        if (child) each(zone.wpWorldMin.x, zone.wpWorldMin.y, zone.wpWorldMax.x, zone.wpWorldMax.y, NAN, 0);
        for (uint32 n = 0; n < def->uNavCellCount; ++n)
        {
            const NavCell &c = def->arNavCells[n];
            if (c.uFlags & 1)
                each(o.x + c.tMin.x, o.y + c.tMin.y, o.x + c.tMax.x, o.y + c.tMax.y, o.z + (c.tMin.z + c.tMax.z) / 2,
                     std::fabs(c.tMax.z - c.tMin.z) / 2);
        }
    }

    // True when the floor changed. Scenes arrive as the hero gets near them.
    bool Refresh(SWorldID id)
    {
        std::vector<const SceneCommonData *> list;
        SceneCommonDataIterator it;
        SceneCommonData *s;
        while (SceneCommonDataArrayIterate(it, s, SkipHolodeckScenes))
            if (s->idSWorld == id && s->ptNavZoneInst) list.push_back(s);
        size_t which = list.size();
        for (auto *c : list) which = which * 31 + (size_t)(uint32)c->idSScene;
        if (id == world && (list.empty() || which == scenes)) return false;
        if (id != world) { aim = {0, 0}; floor.clear(); slope.clear(); seen.clear(); blocks.clear(); bumps.clear(); gates.clear(); w = h = 0; }
        Map old;
        old.left = left; old.bottom = bottom; old.w = w; old.h = h;
        old.floor.swap(floor); old.slope.swap(slope); old.seen.swap(seen);
        world = id;
        scenes = which;
        if (list.empty()) { w = h = 0; floor.clear(); slope.clear(); seen.clear(); return true; }
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (auto *c : list)
        {
            const auto &z = *c->ptNavZoneInst;
            x0 = std::min(x0, z.wpWorldMin.x); y0 = std::min(y0, z.wpWorldMin.y);
            x1 = std::max(x1, z.wpWorldMax.x); y1 = std::max(y1, z.wpWorldMax.y);
        }
        if (w && h)
        {
            // Far scenes are taken away again. Remember their floor, or the search forgets
            // the corridors it has not been down yet.
            x0 = std::min(x0, left * kStep); y0 = std::min(y0, bottom * kStep);
            x1 = std::max(x1, (left + w) * kStep); y1 = std::max(y1, (bottom + h) * kStep);
        }
        left = int(std::floor(x0 / kStep)); bottom = int(std::floor(y0 / kStep));
        w = int(std::ceil(x1 / kStep)) - left; h = int(std::ceil(y1 / kStep)) - bottom;
        if (w <= 0 || h <= 0 || int64_t(w) * h > 12000000) { w = h = 0; floor.clear(); seen.clear(); return true; }
        floor.assign(size_t(w) * h, NAN);
        slope.assign(floor.size(), 0);
        seen.assign(floor.size(), 0);
        for (int j = 0; j < old.h; ++j)
            for (int i = 0; i < old.w; ++i)
            {
                const int c = j * old.w + i, n = (j + old.bottom - bottom) * w + i + old.left - left;
                floor[n] = old.floor[c];
                slope[n] = old.slope[c];
                seen[n] = old.seen[c];
            }
        for (auto *c : list) if (c->idSSceneParent == -1) Paint(*c->ptNavZoneInst, false);
        for (auto *c : list) if (c->idSSceneParent != -1) Paint(*c->ptNavZoneInst, true);
        edge.assign(floor.size(), 0);
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i)
                for (int b = -1; b <= 1 && Open(j * w + i) && !edge[j * w + i]; ++b)
                    for (int a = -1; a <= 1; ++a)
                        if (i + a < 0 || j + b < 0 || i + a >= w || j + b >= h || !Open((j + b) * w + i + a))
                            edge[j * w + i] = 1;
        return true;
    }

    // For looking at the floor when a route goes wrong: "left bottom w h", then the heights.
    void Dump(const char *path) const
    {
        FILE *f = fopen(path, "w");
        if (!f) return;
        fprintf(f, "%d %d %d %d\n", left, bottom, w, h);
        for (int c = 0; c < w * h; ++c)
            fprintf(f, "%d%c", Open(c) ? int(floor[c] * 10) : -99999, c % w == w - 1 ? '\n' : ' ');
        fclose(f);
    }

    int Nearest(float x, float y, int reach, float z = NAN) const
    {
        int best = -1;
        float closest = 1e9f;
        for (int j = -reach; j <= reach; ++j)
            for (int i = -reach; i <= reach; ++i)
            {
                const int c = At(x + i * kStep, y + j * kStep);
                // With a height, only floor at that height: a balcony is not the room below it.
                if (!Open(c) || (!std::isnan(z) && std::fabs(floor[c] - z) > 8 + slope[c])) continue;
                const Spot p = Center(c);
                const float d = hypotf(p.x - x, p.y - y);
                if (d < closest) { closest = d; best = c; }
            }
        return best;
    }

    bool Blocked(const Spot &p) const
    {
        for (const auto &b : blocks) if (hypotf(p.x - b.x, p.y - b.y) < b.r) return true;
        return false;
    }

    bool Shut(const Spot &p) const
    {
        for (const auto &g : gates)
        {
            const float x = p.x - g.x, y = p.y - g.y, ahead = x * g.dx + y * g.dy;
            if (ahead > 2 && ahead < 9 && std::fabs(x * g.dy - y * g.dx) < 13) return true;
        }
        return false;
    }

    void Flood(int start)
    {
        dist.assign(floor.size(), 1e9f);
        from.assign(floor.size(), kUnset);
        typedef std::pair<float, int> Item;
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
        dist[start] = 0;
        open.push({0.f, start});
        while (!open.empty())
        {
            const auto [d, c] = open.top();
            open.pop();
            if (d > dist[c]) continue;
            const int i = c % w, j = c / w;
            for (int b = -1; b <= 1; ++b)
                for (int a = -1; a <= 1; ++a)
                {
                    if ((!a && !b) || i + a < 0 || j + b < 0 || i + a >= w || j + b >= h) continue;
                    const int n = (j + b) * w + i + a;
                    if (!Open(n) || Ledge(n, c)) continue;
                    // Never cut a corner the hero's body would catch on.
                    if (a && b && (!Open(j * w + i + a) || !Open((j + b) * w + i))) continue;
                    float cost = (a && b ? 3.54f : 2.5f) * (edge[n] ? 2.2f : 1.f);
                    if (!gates.empty() && Shut(Center(n))) continue;
                    if (!blocks.empty() && Blocked(Center(n))) cost *= 30;
                    if (d + cost < dist[n]) { dist[n] = d + cost; from[n] = c; open.push({d + cost, n}); }
                }
        }
    }

    bool Straight(Spot a, Spot b) const
    {
        const float len = hypotf(b.x - a.x, b.y - a.y);
        const int n = int(len / 1.2f) + 1;
        int last = -1;
        for (int k = 0; k <= n; ++k)
        {
            const Spot p = {a.x + (b.x - a.x) * k / n, a.y + (b.y - a.y) * k / n};
            const int c = At(p.x, p.y);
            if (!Open(c)) { if (k < 2) continue; return false; }
            if (k > 1 && k < n - 1 && edge[c] && len > 6) return false;
            if (last >= 0 && Ledge(last, c)) return false;
            if (!blocks.empty() && Blocked(p)) return false;
            if (!gates.empty() && Shut(p)) return false;
            last = c;
        }
        return true;
    }

    // The farthest point of the route that can be walked to in a straight line.
    Spot Leg(Spot here, int goal) const
    {
        std::vector<int> route;
        for (int c = goal; c != kUnset; c = from[c]) route.push_back(c);
        std::reverse(route.begin(), route.end());
        size_t pick = std::min<size_t>(2, route.size() - 1);
        for (size_t k = pick + 1; k < route.size() && k < 16; ++k)
            if (Straight(here, Center(route[k]))) pick = k;
        return Center(route[pick]);
    }

    void Look(int start, float radius)
    {
        const Spot o = Center(start);
        const int r = int(radius / kStep), i = start % w, j = start / w;
        for (int b = std::max(0, j - r); b <= std::min(h - 1, j + r); ++b)
            for (int a = std::max(0, i - r); a <= std::min(w - 1, i + r); ++a)
            {
                const int c = b * w + a;
                const Spot p = Center(c);
                if (dist[c] < radius * 2.5f && hypotf(p.x - o.x, p.y - o.y) < radius) seen[c] = 1;
            }
    }

    // Size of the unseen area around a square, counted up to a limit.
    int Unseen(int start, int limit) const
    {
        std::vector<int> queue{start};
        for (size_t k = 0; k < queue.size() && int(queue.size()) < limit; ++k)
            for (int d : {-1, 1, -w, w})
            {
                const int n = queue[k] + d;
                if (n < 0 || n >= w * h || !Open(n) || seen[n] || dist[n] > 1e8f) continue;
                if (std::find(queue.begin(), queue.end(), n) == queue.end()) queue.push_back(n);
            }
        return int(queue.size());
    }

    // The nearest unexplored floor, preferring what lies towards (toward) when given.
    int Frontier(const Spot *toward) 
    {
        // Finish what was started, unless something much nearer turns up.
        auto cost = [&](int c) {
            const Spot p = Center(c);
            return dist[c] + (toward ? 1.5f * hypotf(p.x - toward->x, p.y - toward->y) : 0);
        };
        const int held = aim.x == 0 && aim.y == 0 ? -1 : At(aim.x, aim.y);
        const bool keep = held >= 0 && Open(held) && !seen[held] && dist[held] < 1e8f;
        for (int tries = 0; tries < 40; ++tries)
        {
            int best = -1;
            float score = 1e8f;
            for (size_t c = 0; c < floor.size(); ++c)
            {
                if (seen[c] || dist[c] > 1e8f || edge[c]) continue;
                const float s = cost(int(c));
                if (s < score) { score = s; best = int(c); }
            }
            if (best < 0) { aim = {0, 0}; return -1; }
            if (keep && score > cost(held) * .5f) return held;
            if (Unseen(best, 50) >= 50) { aim = Center(best); return best; }
            // A nook. Looking at it from here is enough.
            std::vector<int> queue{best};
            seen[best] = 1;
            for (size_t k = 0; k < queue.size(); ++k)
                for (int d : {-1, 1, -w, w})
                {
                    const int n = queue[k] + d;
                    if (n >= 0 && n < w * h && Open(n) && !seen[n] && dist[n] < 1e8f) { seen[n] = 1; queue.push_back(n); }
                }
        }
        return -1;
    }
};

struct Plan {
    Map map;
    int mode = 0;
    Spot goal{0,0}, leg{0,0}, target{0,0};
    float left = -1;
    int result = 0;  // 1 full route, 2 nearest reachable floor, 3 exploring, 4 nothing left
    int64_t next = 0, still = 0, look = 0;
    Spot anchor{0,0}, tried{0,0};
    bool reached = false;
    int sweeps = 0;  // times this area was searched with nothing left
    int was = 0;

    // How much floor counts as searched by standing here. Some things only happen when the hero
    // is close by, so a second search of the same place goes into every corner.
    float Sight() const { return sweeps ? 14.f : 38.f; }

    // Walking distance to a place nearby, or -1 when its floor is not connected to ours.
    float Reach(Spot p, float z) const
    {
        if (map.dist.size() != map.floor.size() || map.floor.empty()) return -1;
        const int c = map.Nearest(p.x, p.y, 3, z);
        return c < 0 || map.dist[c] > 1e8f ? -1 : map.dist[c];
    }

    // Returns the direction to walk. tick is in milliseconds of the game's clock.
    bool Steer(int64_t tick, SWorldID world, Spot here, int wanted, Spot to, float height, float &dx, float &dy)
    {
        if (map.world != world) sweeps = 0;
        const bool changed = map.Refresh(world) || wanted != mode || hypotf(to.x - goal.x, to.y - goal.y) > 3;
        map.blocks.erase(std::remove_if(map.blocks.begin(), map.blocks.end(),
                                        [&](const Map::Block &b) { return b.until < tick; }), map.blocks.end());
        map.gates.erase(std::remove_if(map.gates.begin(), map.gates.end(),
                                       [&](const Map::Gate &g) { return g.until < tick; }), map.gates.end());
        bool stuck = false;
        if (hypotf(here.x - anchor.x, here.y - anchor.y) > 2 || wanted == 0 || wanted != mode || tick - look > 400)
        {
            anchor = here;
            still = tick;
        }
        else if (tick - still > 1100)
        {
            // Something the floor does not know about is in the way.
            const float len = std::max(.1f, hypotf(leg.x - here.x, leg.y - here.y));
            // The third time in the same place, it is a shut gate. Look elsewhere for its lever.
            const float ux = (leg.x - here.x) / len, uy = (leg.y - here.y) / len;
            int before = 0;
            for (const auto &b : map.bumps)
                before += hypotf(b.x - here.x, b.y - here.y) < 12 && b.dx * ux + b.dy * uy > .6f && b.until > tick;
            map.bumps.push_back({here.x, here.y, ux, uy, tick + 90000});
            if (before > 1) map.gates.push_back({here.x, here.y, ux, uy, tick + 240000});
            map.blocks.push_back({here.x + (leg.x - here.x) / len * 5, here.y + (leg.y - here.y) / len * 5, 4, tick + 25000});
            still = tick;
            stuck = true;
        }
        look = tick;
        mode = wanted;
        goal = to;
        const int start = map.w ? map.Nearest(here.x, here.y, 4) : -1;
        if (start < 0) { result = 0; left = -1; return false; }
        if (changed || stuck || tick >= next || hypotf(leg.x - here.x, leg.y - here.y) < 4)
        {
            next = tick + 600;
            map.Flood(start);
            map.Look(start, Sight());
            int end = -1;
            result = 0;
            if (mode != 2)
            {
                end = map.Nearest(goal.x, goal.y, 4, height);
                result = 1;
                if (end < 0 || map.dist[end] > 1e8f) end = -1;
            }
            // The walkable place nearest the goal, for a goal inside a wall, a portal or a chest.
            float closest = 1e9f;
            int beside = -1;
            if (end < 0 && mode != 2)
                for (size_t c = 0; c < map.floor.size(); ++c)
                {
                    if (map.dist[c] > 1e8f) continue;
                    const Spot p = map.Center(int(c));
                    const float d = hypotf(p.x - goal.x, p.y - goal.y);
                    if (d < closest) { closest = d; beside = int(c); }
                }
            // Go there at once when it is close enough. Farther off, look at it once, then explore.
            if (wanted != was || hypotf(tried.x - goal.x, tried.y - goal.y) > 12) reached = false;
            tried = goal;
            was = wanted;
            if (beside >= 0 && hypotf(map.Center(beside).x - here.x, map.Center(beside).y - here.y) < 9) reached = true;
            if (end < 0 && closest < (reached ? 35 : 130)) end = beside;
            if (end < 0 && mode >= 2)
            {
                end = map.Frontier(mode == 3 ? &goal : nullptr);
                result = 3;
                if (end < 0)
                {
                    // Seen it all. Start over, since a door or a lift may have opened the way.
                    std::fill(map.seen.begin(), map.seen.end(), 0);
                    ++sweeps;
                    map.Look(start, Sight());
                    result = 4;
                    map.gates.clear();
                }
            }
            if (end < 0) { end = beside; if (result == 1) result = 2; }
            if (end < 0) { left = -1; return false; }
            left = map.dist[end];
            target = map.Center(end);
            leg = map.Leg(here, end);
            if (end == start && mode != 2) leg = goal;
        }
        if (!mode) return false;
        dx = leg.x - here.x;
        dy = leg.y - here.y;
        return true;
    }
};

}  // namespace CampaignNav
