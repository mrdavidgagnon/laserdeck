// Drawing primitives shared by the clip engine. No openFrameworks or ofxLaser
// dependency, so everything here can be unit tested or moved to another backend.
//
// Content space is x,y in -1..1 with y pointing DOWN (y=-1 is the top).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace deck {
constexpr float PI2 = 6.28318530718f;
constexpr int COLS = 8, ROWS = 5, PAGES = 10, LASERS = 4;

inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float fract(float v) { return v - std::floor(v); }
inline float hash1(int n) { uint32_t x = (uint32_t)n * 2654435761u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; return (x & 0xffffff) / float(0xffffff); }

struct V2 { float x = 0, y = 0; };
struct Col {
    float r = 0, g = 0, b = 0;
    Col operator*(float k) const { return {r * k, g * k, b * k}; }
    float peak() const { return std::max(r, std::max(g, b)); }
};
inline Col mix(Col a, Col b, float t) { return {lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t)}; }
inline Col hsv(float h, float s, float v) {
    h = fract(h) * 6.f; int i = (int)h; float f = h - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (i % 6) { case 0: return {v, t, p}; case 1: return {q, v, p}; case 2: return {p, v, t};
                     case 3: return {p, q, v}; case 4: return {t, p, v}; default: return {v, p, q}; }
}
inline Col hueShift(Col c, float d) {
    float mx = c.peak(), mn = std::min(c.r, std::min(c.g, c.b)), dl = mx - mn;
    if (dl < 1e-5f || mx <= 0) return c;
    float h = mx == c.r ? (c.g - c.b) / dl : mx == c.g ? 2 + (c.b - c.r) / dl : 4 + (c.r - c.g) / dl;
    return hsv(h / 6.f + d + 1.f, dl / mx, mx);
}

// A polyline (2+ points), or a single static beam (dot, exactly 1 point).
struct Path {
    std::vector<V2> p;
    std::vector<Col> c;   // one colour per point
    bool raw = false;       // ILDA: a ready-made point stream, played point for point. Black points are blanked moves.
    bool dot() const { return p.size() == 1 && !raw; }
};
using Frame = std::vector<Path>;
} // namespace deck
