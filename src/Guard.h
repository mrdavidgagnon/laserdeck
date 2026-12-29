// Safe / danger zones: the last thing that touches the point stream before it
// goes to the controller. Works in scanner space (0..800 on both axes), after
// every warp, flip, rotation and test pattern.
//
// The rule: a point may be lit only if
//   * it is inside at least one SAFE rectangle, and
//   * it is outside every DANGER rectangle, and
//   * the same is true of the whole line the mirrors travel to reach it, and
//   * the same is true of where the mirrors will be while its colour is still
//     on the wire (scanner sync delays colour by a few points).
// No SAFE rectangle means nothing may be lit. That is deliberate.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace deck {
struct Zone { bool danger = false; float x = 0, y = 0, w = 100, h = 100; bool flipX = false, flipY = false; int turn = 0; };   // turn: quarter turns of the picture
struct GPoint { float x, y, r, g, b; };

class ZoneGuard {
public:
    std::vector<Zone> zones;
    float margin = 6.f;                 // scanner units kept clear around every edge

    bool pointAllowed(float x, float y) const { return insideSafe(x, y) && !inDanger(x, y); }

    bool segmentAllowed(float x0, float y0, float x1, float y1) const {
        if (!finite(x0, y0) || !finite(x1, y1)) return false;
        for (auto& z : zones) if (z.danger && hits(z, x0, y0, x1, y1)) return false;
        // both ends in one SAFE rectangle: rectangles are convex, so all of it is
        for (auto& z : zones) if (!z.danger && in(z, x0, y0) && in(z, x1, y1)) return true;
        // otherwise it may still pass from one SAFE rectangle to an overlapping one
        float len = std::hypot(x1 - x0, y1 - y0);
        int n = std::max(1, (int)std::ceil(len));
        for (int i = 0; i <= n; i++) {
            float t = (float)i / n;
            if (!insideSafe(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t)) return false;
        }
        return true;
    }

    // Blanks whatever is not allowed. `lag` = how many points colour is delayed.
    // Returns the number of lit points that were blanked.
    int apply(std::vector<GPoint>& pts, int lag) const {
        const int n = (int)pts.size();
        if (!n) return 0;
        lag = std::max(0, lag);
        std::vector<char> badSeg(n, 0);  // segment i-1 -> i
        for (int i = 0; i < n; i++) {
            // where the mirrors were before the first point is unknown, so it is never lit
            badSeg[i] = i == 0 || !segmentAllowed(pts[i - 1].x, pts[i - 1].y, pts[i].x, pts[i].y);
        }
        int blanked = 0, nextBad = n;    // the frame end counts as bad: the next frame is unknown
        for (int i = n - 1; i >= 0; i--) {
            if (badSeg[i]) nextBad = i;
            if (nextBad - i <= lag) {
                GPoint& p = pts[i];
                if (p.r > 0 || p.g > 0 || p.b > 0) blanked++;
                p.r = p.g = p.b = 0;
            }
        }
        return blanked;
    }

private:
    static bool finite(float x, float y) { return std::isfinite(x) && std::isfinite(y); }
    bool in(const Zone& z, float x, float y) const {   // SAFE shrinks by the margin
        // a zone edge that is also the edge of the scan field needs no margin
        float l = z.x <= 0 ? 0 : z.x + margin, t = z.y <= 0 ? 0 : z.y + margin;
        float r = z.x + z.w >= 800 ? 800 : z.x + z.w - margin, b = z.y + z.h >= 800 ? 800 : z.y + z.h - margin;
        return x >= l && x <= r && y >= t && y <= b;
    }
    bool insideSafe(float x, float y) const { for (auto& z : zones) if (!z.danger && in(z, x, y)) return true; return false; }
    bool inDanger(float x, float y) const { for (auto& z : zones) if (z.danger && hits(z, x, y, x, y)) return true; return false; }
    bool hits(const Zone& z, float x0, float y0, float x1, float y1) const { // DANGER grows by the margin
        float lo[2] = {z.x - margin, z.y - margin}, hi[2] = {z.x + z.w + margin, z.y + z.h + margin};
        float o[2] = {x0, y0}, d[2] = {x1 - x0, y1 - y0}, t0 = 0, t1 = 1;
        for (int k = 0; k < 2; k++) {
            if (std::fabs(d[k]) < 1e-7f) { if (o[k] < lo[k] || o[k] > hi[k]) return false; continue; }
            float a = (lo[k] - o[k]) / d[k], b = (hi[k] - o[k]) / d[k];
            if (a > b) std::swap(a, b);
            t0 = std::max(t0, a); t1 = std::min(t1, b);
            if (t0 > t1) return false;
        }
        return true;
    }
};
} // namespace deck
