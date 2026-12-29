// The looks. A clip is a shape plus a handful of settings. With speed 0 it is a still picture and
// any movement comes from the FX. With a speed it moves by itself, in time with the beat.
#pragma once
#include "Ilda.h"

namespace deck {
enum Gen { G_FAN, G_SHEET, G_TUNNEL, G_CONE, G_WAVE, G_DOUBLEWAVE, G_POLY, G_STAR, G_LISSA, G_SPIRAL, G_ROSE, G_GRID,
           G_ORBIT, G_SPARKLE, G_FINGERS, G_SCISSOR, G_ZIGZAG, G_RAIN, G_RINGS, G_PROP, G_RADAR, G_BOXTUNNEL, G_COUNT, G_ILDA = 100 };
inline const char* genName(int g, bool moving = false) {
    static const char* m[] = {"Beam fan", "Sheet", "Tunnel", "Cone gap", "Wave", "Double wave", "Polygon", "Star", "Lissajous",
        "Spiral", "Rose", "Beam grid", "Orbit beams", "Sparkle", "Fingers", "Scissors", "Zigzag", "Rain", "Rings", "Propeller", "Radar", "Box tunnel"};
    if (moving && g >= 0 && g < G_COUNT) return m[g];
    static const char* n[] = {"Beam fan", "Sheet", "Tunnel", "Cone gap", "Wave", "Double wave", "Polygon", "Star", "Lissajous",
        "Spiral", "Rose", "Beam grid", "Beam ring", "Scatter", "Fingers", "Cross", "Zigzag", "Dashes", "Rings", "Spokes", "Swirl", "Boxes"};
    return g == G_ILDA ? "ILDA file" : g >= 0 && g < G_COUNT ? n[g] : "?";
}
enum ColMode { C_SOLID, C_GRADIENT, C_RAINBOW, C_HALF, C_ALTERNATE, C_COMET, C_COUNT };
inline const char* colName(int c, bool moving = false) {
    if (moving && c == C_HALF) return "Hue cycle"; if (moving && c == C_COMET) return "Chase";
    static const char* n[] = {"Solid", "Gradient", "Rainbow", "Half", "Alternate", "Comet"};
    return c >= 0 && c < C_COUNT ? n[c] : "?";
}

struct Clip {
    bool used = false;
    std::string name;
    int gen = 0, count = 5, colMode = 0;
    float size = .7f, amount = .5f, speed = 0;   // speed: cycles per beat, 0 = still
    float hueA = .33f, hueB = .6f, sat = 1.f;
    int zones = 0xFFFF;                             // which projection zones: 4 bits per laser
    bool span = false;                              // one picture stretched across those zones, instead of a copy in each
    std::string file;                               // ILDA clips: file name inside data/ilda
    std::shared_ptr<const IldaAnim> anim;           // loaded in the background, null until ready
    // ILDA files carry no frame rate. speed 0 = free running at 10 to 40 frames a second (amount); otherwise the file is stretched to the beat.
    bool ilda() const { return gen == G_ILDA; }
    bool moves() const { return ilda() ? anim && anim->frames.size() > 1 : speed > 0; }
    float fps() const { return 10 + 30 * amount; }
    float cyclesPerSecond(float bpm) const { return ilda() && speed <= 0 ? (anim && anim->ok() ? fps() / anim->frames.size() : 0) : speed * bpm / 60.f; }
    // Locked to the tempo: a free-running ILDA file is nudged to the nearest whole loop length (1/2, 1, 2, 4, 8 ... beats).
    float cyclesPerBeat(float bpm) const { if (!ilda() || speed > 0) return speed; float c = cyclesPerSecond(bpm) * 60.f / bpm; return c <= 0 ? 0 : 1.f / std::max(.5f, std::pow(2.f, std::round(std::log2(1.f / c)))); }
};

inline bool usesShape(const Clip& c) { return !(c.gen == G_TUNNEL || c.gen == G_POLY || c.gen == G_SPIRAL || (c.gen == G_SHEET && c.count < 2)); }

inline Col clipCol(const Clip& c, float u, int elem) {
    Col a = hsv(c.hueA, c.sat, 1), b = hsv(c.hueB, c.sat, 1);
    switch (c.colMode) {
        case C_GRADIENT: return mix(a, b, .5f - .5f * std::cos(u * PI2));   // seamless on closed shapes
        case C_RAINBOW: return hsv(c.hueA + u, c.sat, 1);
        case C_HALF: return u < .4999f ? a : b;
        case C_ALTERNATE: return elem % 2 ? b : a;
        case C_COMET: return mix(b * .25f, a, u * u);
        default: return a;
    }
}

inline void addDot(Frame& f, V2 p, Col c) { f.push_back({{p}, {c}}); }
template <class F> void addCurve(Frame& f, const Clip& c, int n, int elem, F fn, float u0 = 0, float u1 = 1) {
    Path p; p.p.reserve(n + 1); p.c.reserve(n + 1);
    for (int i = 0; i <= n; i++) { float u = lerpf(u0, u1, (float)i / n); p.p.push_back(fn(u)); p.c.push_back(clipCol(c, u, elem)); }
    f.push_back(std::move(p));
}

// ---- the moving versions
inline Col moveCol(const Clip& c, float u, int elem, float t) {
    Col a = hsv(c.hueA, c.sat, 1), b = hsv(c.hueB, c.sat, 1);
    switch (c.colMode) {
        case C_GRADIENT: return mix(a, b, .5f - .5f * std::cos(u * PI2));   // seamless on closed shapes
        case C_RAINBOW: return hsv(c.hueA + u, c.sat, 1);
        case C_HALF: return hsv(c.hueA + t, c.sat, 1);
        case C_ALTERNATE: return elem % 2 ? b : a;
        case C_COMET: { float d = fract(u - t); return mix(b * .25f, a, d * d); }
        default: return a;
    }
}

template <class F> void moveCurve(Frame& f, const Clip& c, int n, float t, int elem, F fn, float u0 = 0, float u1 = 1) {
    Path p; p.p.reserve(n + 1); p.c.reserve(n + 1);
    for (int i = 0; i <= n; i++) { float u = lerpf(u0, u1, (float)i / n); p.p.push_back(fn(u)); p.c.push_back(moveCol(c, u, elem, t)); }
    f.push_back(std::move(p));
}

inline Frame generateMoving(const Clip& c, float t) {
    Frame f;
    const int n = std::max(1, c.count);
    const float S = c.size, A = c.amount, sw = std::sin(t * PI2), cw = std::cos(t * PI2);
    auto spread = [&](int i, int m) { return m < 2 ? 0.f : -1.f + 2.f * i / (m - 1); };
    switch (c.gen) {
    case G_FAN: for (int i = 0; i < n; i++) { float k = spread(i, n); addDot(f, {k * S * (1 - A * (.5f + .5f * sw)), -.15f * A * std::cos(k * 3 + t * PI2)}, moveCol(c, (float)i / n, i, t)); } break;
    case G_SHEET: for (int i = 0; i < std::min(n, 4); i++) { float y = A * std::sin((t + (float)i / std::min(n, 4)) * PI2); moveCurve(f, c, 24, t, i, [&](float u) { return V2{(u * 2 - 1) * S, y}; }); } break;
    case G_TUNNEL: { float r = S * (1 - .5f * A * (.5f + .5f * sw)); moveCurve(f, c, 64, t, 0, [&](float u) { return V2{r * std::cos((u + t) * PI2), r * std::sin((u + t) * PI2)}; }); break; }
    case G_CONE: { float len = clampf(1 - A * .8f, .1f, 1) / n; for (int i = 0; i < n; i++) moveCurve(f, c, std::max(8, 48 / n), t, i, [&](float u) { float a = (t + (float)i / n + (u - (float)i / n)) * PI2; return V2{S * std::cos(a), S * std::sin(a)}; }, (float)i / n, (float)i / n + len); break; }
    case G_WAVE: moveCurve(f, c, 64, t, 0, [&](float u) { return V2{(u * 2 - 1) * S, A * .6f * std::sin((u * n * .5f + t) * PI2)}; }); break;
    case G_DOUBLEWAVE: for (int k = 0; k < 2; k++) moveCurve(f, c, 48, t, k, [&](float u) { return V2{(u * 2 - 1) * S, (k ? -1 : 1) * A * .6f * std::sin((u * n * .5f + (k ? -t : t)) * PI2)}; }); break;
    case G_POLY: { int m = std::max(3, n); float r = S * (1 - .4f * A * (.5f + .5f * sw)); moveCurve(f, c, m * 8, t, 0, [&](float u) { float s = u * m; int i = (int)s; float k = s - i; if (i >= m) { i = m - 1; k = 1; } float a0 = ((float)i / m + t) * PI2, a1 = ((float)(i + 1) / m + t) * PI2; return V2{r * lerpf(std::cos(a0), std::cos(a1), k), r * lerpf(std::sin(a0), std::sin(a1), k)}; }); break; }
    case G_STAR: { int m = std::max(3, n) * 2; moveCurve(f, c, m * 4, t, 0, [&](float u) { float s = u * m; int i = (int)s; float k = s - i; if (i >= m) { i = m - 1; k = 1; } auto P = [&](int j) { float r = (j % 2 ? lerpf(.9f, .25f, A) : 1.f) * S, a = ((float)j / m + t) * PI2; return V2{r * std::cos(a), r * std::sin(a)}; }; V2 a = P(i), b = P(i + 1); return V2{lerpf(a.x, b.x, k), lerpf(a.y, b.y, k)}; }); break; }
    case G_LISSA: moveCurve(f, c, 96, t, 0, [&](float u) { return V2{S * std::sin((u * n + t) * PI2), S * lerpf(.3f, 1, A) * std::sin(u * (n + 1) * PI2)}; }); break;
    case G_SPIRAL: moveCurve(f, c, 80, t, 0, [&](float u) { float a = (u * n * .5f + t) * PI2, r = S * u; return V2{r * std::cos(a), r * std::sin(a)}; }); break;
    case G_ROSE: moveCurve(f, c, 96, t, 0, [&](float u) { float r = S * (1 - A + A * std::cos((u * n + t) * PI2)), a = (u + t * .5f) * PI2; return V2{r * std::cos(a), r * std::sin(a)}; }); break;
    case G_GRID: { int rows = std::max(1, (int)std::lround(1 + A * 3)); for (int j = 0; j < rows; j++) for (int i = 0; i < n; i++) { int k = j % 2 ? n - 1 - i : i; addDot(f, {spread(k, n) * S + .1f * sw, spread(j, rows) * S * .6f + .1f * cw}, moveCol(c, (float)(k + j) / (n + rows), k + j, t)); } break; }
    case G_ORBIT: for (int i = 0; i < n; i++) { float a = (t + (float)i / n) * PI2; addDot(f, {S * std::cos(a), S * lerpf(.1f, 1, A) * std::sin(a)}, moveCol(c, (float)i / n, i, t)); } break;
    case G_SPARKLE: { int b = (int)std::floor(t * 4); for (int i = 0; i < n; i++) { addDot(f, {(hash1(b * 31 + i * 7) * 2 - 1) * S, (hash1(b * 17 + i * 13 + 99) * 2 - 1) * A}, moveCol(c, hash1(b + i), i, t)); } break; }
    case G_FINGERS: for (int i = 0; i < n; i++) { float k = spread(i, n), h = A * (.55f + .45f * std::sin((t + (float)i / n) * PI2)); moveCurve(f, c, 6, t, i, [&](float u) { return V2{k * S, h * ((i % 2 ? 1 - u : u) - .5f)}; }); } break;
    case G_SCISSOR: for (int k = 0; k < 2; k++) { float a = (k ? 1 : -1) * A * 1.4f * sw; moveCurve(f, c, 16, t, k, [&](float u) { float r = (u * 2 - 1) * S; return V2{r * std::cos(a), r * std::sin(a)}; }); } break;
    case G_ZIGZAG: moveCurve(f, c, std::max(2, n * 2) * 4, t, 0, [&](float u) { float s = fract(u * n + t), y = s < .5f ? s * 4 - 1 : 3 - s * 4; return V2{(u * 2 - 1) * S, y * A * .6f}; }); break;
    case G_RAIN: for (int i = 0; i < n; i++) { float x = (hash1(i * 5 + 1) * 2 - 1) * S, y = fract(t + hash1(i * 11 + 3)) * 2 - 1, l = .08f + .3f * A; moveCurve(f, c, 4, t, i, [&](float u) { return V2{x, clampf(y + u * l, -1, 1)}; }); } break;
    case G_RINGS: { int m = std::min(n, 4); for (int i = 0; i < m; i++) { float r = S * fract((float)i / m + t); if (r < .04f) continue; float fade = 1 - A * r / S; moveCurve(f, c, 40, t, i, [&](float u) { return V2{r * std::cos(u * PI2), r * std::sin(u * PI2)}; }); for (auto& k : f.back().c) k = k * fade; } break; }
    case G_PROP: { int m = std::min(n, 6); for (int i = 0; i < m; i++) { float a = (t + .5f * i / m) * PI2; moveCurve(f, c, 16, t, i, [&](float u) { float r = (u * 2 - 1) * S; return V2{r * std::cos(a), r * std::sin(a) * lerpf(.2f, 1, A)}; }); } break; }
    case G_RADAR: { int m = std::min(n, 5); for (int i = 0; i < m; i++) { float a = (t + (float)i / m) * PI2; moveCurve(f, c, 12, t, i, [&](float u) { return V2{u * S * std::cos(a + u * A), u * S * std::sin(a + u * A)}; }); } break; }
    case G_BOXTUNNEL: { int m = std::min(n, 3); for (int i = 0; i < m; i++) { float r = S * fract((float)i / m + t), a = A * t * PI2; if (r < .05f) continue; moveCurve(f, c, 32, t, i, [&](float u) { float s = u * 4; int e = std::min(3, (int)s); float k = s - e; static const float cx[] = {-1, 1, 1, -1, -1}, cy[] = {-1, -1, 1, 1, -1}; float x = r * lerpf(cx[e], cx[e + 1], k), y = r * lerpf(cy[e], cy[e + 1], k); return V2{.7f * (x * std::cos(a) - y * std::sin(a)), .7f * (x * std::sin(a) + y * std::cos(a))}; }); } break; }
    }
    return f;
}

// t = how far through its loop a moving clip is, in cycles. Still clips ignore it.
inline Frame generate(const Clip& c, float t = 0) {
    Frame f;
    if (c.ilda()) {
        if (!c.anim || !c.anim->ok()) return f;
        const int N = (int)c.anim->frames.size(); f = c.anim->frames[std::min(N - 1, (int)(fract(t) * N))];
        int e = 0; for (auto& p : f) { for (size_t i = 0; i < p.p.size(); i++) { if (c.colMode != C_SOLID) p.c[i] = clipCol(c, p.p[i].x * .5f + .5f, e) * p.c[i].peak(); p.p[i].x *= c.size; p.p[i].y *= c.size; } e++; }
        return f;
    }
    if (c.speed > 0) return generateMoving(c, t);
    const int n = std::max(1, c.count);
    const float S = c.size, A = c.amount;
    auto spread = [&](int i, int m) { return m < 2 ? 0.f : -1.f + 2.f * i / (m - 1); };
    auto col = [&](int i, int m) { return clipCol(c, m < 2 ? 0.f : (float)i / m, i); };
    auto at = [&](float r, float turns) { return V2{r * std::cos(turns * PI2), r * std::sin(turns * PI2)}; };
    auto corners = [&](int m, auto P) { addCurve(f, c, m * 8, 0, [&](float u) { float s = u * m; int i = std::min(m - 1, (int)s); float k = s - i; V2 a = P(i), b = P(i + 1); return V2{lerpf(a.x, b.x, k), lerpf(a.y, b.y, k)}; }); };
    switch (c.gen) {
    case G_FAN: for (int i = 0; i < n; i++) { float k = spread(i, n); addDot(f, {k * S, A * .5f * (k * k - .5f)}, col(i, n)); } break;       // shape = how much the fan arches
    case G_SHEET: { int m = std::min(n, 4); for (int i = 0; i < m; i++) { float y = spread(i, m) * A; addCurve(f, c, 24, i, [&](float u) { return V2{(u * 2 - 1) * S, y}; }); } break; }
    case G_TUNNEL: addCurve(f, c, 64, 0, [&](float u) { return at(S, u - .25f); }); break;
    case G_CONE: { float len = clampf(1 - A * .8f, .1f, 1) / n; for (int i = 0; i < n; i++) addCurve(f, c, std::max(8, 48 / n), i, [&](float u) { return at(S, u - .25f - len / 2); }, (float)i / n, (float)i / n + len); break; }
    case G_WAVE: addCurve(f, c, 64, 0, [&](float u) { return V2{(u * 2 - 1) * S, A * .6f * std::sin(u * n * .5f * PI2)}; }); break;
    case G_DOUBLEWAVE: for (int k = 0; k < 2; k++) addCurve(f, c, 48, k, [&](float u) { return V2{(u * 2 - 1) * S, (k ? -1 : 1) * A * .6f * std::sin(u * n * .5f * PI2)}; }); break;
    case G_POLY: { int m = std::max(3, n); corners(m, [&](int i) { return at(S, (float)i / m - .25f + (m % 2 ? 0 : .5f / m)); }); break; }
    case G_STAR: { int m = std::max(3, n) * 2; corners(m, [&](int j) { return at((j % 2 ? lerpf(.9f, .25f, A) : 1.f) * S, (float)j / m - .25f); }); break; }
    case G_LISSA: addCurve(f, c, 96, 0, [&](float u) { return V2{S * std::sin(u * n * PI2), S * lerpf(.3f, 1, A) * std::sin(u * (n + 1) * PI2)}; }); break;
    case G_SPIRAL: addCurve(f, c, 80, 0, [&](float u) { return at(S * u, u * n * .5f); }); break;
    case G_ROSE: addCurve(f, c, 96, 0, [&](float u) { return at(S * (1 - A + A * std::cos(u * n * PI2)), u - .25f); }); break;
    case G_GRID: { int rows = std::max(1, (int)std::lround(1 + A * 3)); for (int j = 0; j < rows; j++) for (int i = 0; i < n; i++) { int k = j % 2 ? n - 1 - i : i; addDot(f, {spread(k, n) * S, spread(j, rows) * S * .6f}, clipCol(c, (float)(k + j) / (n + rows), k + j)); } break; }
    case G_ORBIT: { float o = A < .3f ? .25f / n : -.25f + (n % 2 ? 0 : .5f / n); for (int i = 0; i < n; i++) { V2 p = at(S, (float)i / n + o); addDot(f, {p.x, p.y * lerpf(.1f, 1, A)}, col(i, n)); } break; }         // a flat ring is turned a little so its beams don't pair up
    case G_SPARKLE: for (int i = 0; i < n; i++) addDot(f, {(fract(.5f + (i + 1) * .7549f) * 2 - 1) * S, (fract(.5f + (i + 1) * .5698f) * 2 - 1) * A}, col(i, n)); break;       // evenly scattered, never clumped
    case G_FINGERS: for (int i = 0; i < n; i++) { float k = spread(i, n), h = A * (.6f + .4f * std::cos(k * PI2 * .5f)); addCurve(f, c, 6, i, [&](float u) { return V2{k * S, h * ((i % 2 ? 1 - u : u) - .5f) * 1.4f}; }); } break;
    case G_SCISSOR: for (int k = 0; k < 2; k++) { float a = (k ? 1 : -1) * A * 1.4f; addCurve(f, c, 16, k, [&](float u) { float r = (u * 2 - 1) * S; return V2{r * std::cos(a), r * std::sin(a)}; }); } break;
    case G_ZIGZAG: addCurve(f, c, std::max(2, n * 2) * 4, 0, [&](float u) { float s = fract(std::min(u, .99999f) * n), y = s < .5f ? s * 4 - 1 : 3 - s * 4; return V2{(u * 2 - 1) * S, y * A * .6f}; }); break;
    case G_RAIN: for (int i = 0; i < n; i++) { float x = spread(i, n) * S, l = .08f + .3f * A, y = (fract(.5f + i * .618f) * 2 - 1) * std::max(0.f, S - l / 2); addCurve(f, c, 4, i, [&](float u) { return V2{x, y + (u - .5f) * l}; }); } break;
    case G_RINGS: { int m = std::min(n, 4); for (int i = 0; i < m; i++) { float r = S * (i + 1) / m, fade = 1 - A * .6f * i / m; addCurve(f, c, 40, i, [&](float u) { return at(r, u - .25f); }); for (auto& k : f.back().c) k = k * fade; } break; }
    case G_PROP: { int m = std::min(n, 6); for (int i = 0; i < m; i++) addCurve(f, c, 16, i, [&](float u) { V2 p = at((u * 2 - 1) * S, .5f * i / m - .25f); return V2{p.x, p.y * lerpf(.2f, 1, A)}; }); break; }
    case G_RADAR: { int m = std::min(n, 5); for (int i = 0; i < m; i++) addCurve(f, c, 12, i, [&](float u) { return at(u * S, (float)i / m - .25f + u * A * .25f); }); break; }
    case G_BOXTUNNEL: { int m = std::min(n, 3); for (int i = 0; i < m; i++) { float r = S * (i + 1) / m, o = .125f + A * .125f * (m - 1 - i); addCurve(f, c, 32, i, [&](float u) { float s = u * 4; int e = std::min(3, (int)s); float k = s - e; V2 a = at(r, e * .25f + o), b = at(r, (e + 1) * .25f + o); return V2{lerpf(a.x, b.x, k), lerpf(a.y, b.y, k)}; }); } break; }
    }
    return f;
}

inline Clip ildaClip(const std::string& file) { Clip c; c.used = true; c.gen = G_ILDA; c.file = file; c.name = file.substr(0, file.find_last_of('.')).substr(0, 16); c.size = .9f; c.amount = .5f; c.speed = 0; return c; }
inline Clip mk(const char* name, int gen, int count, float size, float amount, int cm, float ha, float hb = .6f, float sat = 1, float speed = 0) {
    Clip c; c.used = true; c.name = name; c.gen = gen; c.count = count; c.size = size; c.amount = amount; c.colMode = cm; c.speed = speed; c.hueA = ha; c.hueB = hb; c.sat = sat; return c;
}
// Names from when clips moved by themselves.
inline std::string stillName(const std::string& n) { static const char* m[][2] = {{"Slow wave", "Wave"}, {"Orbit 4", "Ring of 4"}, {"Sparkle", "Scatter"}, {"Fan breathe", "Arched fan"}, {"Fast wave", "Tight wave"}, {"Orbit flat", "Flat ring"}, {"Finger run", "Rainbow bars"}, {"Colour spark", "Colour dots"}, {"Scissors", "Cross"}, {"Rain", "Dashes"}, {"Fan chase", "Comet fan"}, {"Propeller", "Spokes"}, {"Radar", "Swirl"}, {"Hue tunnel", "Split tunnel"}, {"Chase wave", "Comet wave"}, {"Orbit white", "White ring"}, {"Box tunnel", "Boxes"}}; for (auto& k : m) if (n == k[0]) return k[1]; return n; }
// Factory looks, laid out so each column is one family (columns are exclusive in LAYER mode).
inline std::vector<Clip> factoryClips() {
    std::vector<Clip> v(PAGES * ROWS * COLS);
    const Clip p1[ROWS][COLS] = {
     {mk("Fan 5", G_FAN, 5, .8f, .3f, C_SOLID, .33f), mk("Sheet", G_SHEET, 1, .9f, .45f, C_SOLID, .6f), mk("Tunnel", G_TUNNEL, 1, .75f, .3f, C_SOLID, .33f), mk("Wave", G_WAVE, 3, .95f, .5f, C_SOLID, .5f), mk("Triangle", G_POLY, 3, .7f, .2f, C_SOLID, .83f), mk("Ring of 4", G_ORBIT, 4, .7f, .8f, C_SOLID, .33f), mk("Fingers", G_FINGERS, 6, .85f, .8f, C_SOLID, .6f), mk("Scatter", G_SPARKLE, 6, .9f, .5f, C_SOLID, 0, 0, 0)},
     {mk("Arched fan", G_FAN, 8, .9f, .9f, C_GRADIENT, .5f, .83f), mk("Two sheets", G_SHEET, 2, .9f, .5f, C_ALTERNATE, .33f, .6f), mk("Cone gap", G_CONE, 1, .75f, .35f, C_SOLID, .6f), mk("Tight wave", G_WAVE, 5, .95f, .6f, C_GRADIENT, .6f, .85f), mk("Square", G_POLY, 4, .7f, .3f, C_GRADIENT, 0, .1f), mk("Flat ring", G_ORBIT, 6, .9f, .05f, C_ALTERNATE, .33f, .6f), mk("Rainbow bars", G_FINGERS, 8, .9f, .9f, C_RAINBOW, 0), mk("Colour dots", G_SPARKLE, 8, .9f, .6f, C_RAINBOW, 0)},
     {mk("Fan alt", G_FAN, 8, .9f, .2f, C_ALTERNATE, 0, .6f), mk("Rainbow sheet", G_SHEET, 1, .95f, .4f, C_RAINBOW, 0), mk("Cone thirds", G_CONE, 3, .75f, .4f, C_ALTERNATE, .33f, .83f), mk("Double wave", G_DOUBLEWAVE, 3, .95f, .5f, C_ALTERNATE, .5f, .83f), mk("Star", G_STAR, 5, .75f, .7f, C_SOLID, .15f), mk("Beam grid", G_GRID, 6, .85f, .4f, C_GRADIENT, .33f, .6f), mk("Cross", G_SCISSOR, 1, .9f, .5f, C_ALTERNATE, .33f, .6f), mk("Dashes", G_RAIN, 8, .9f, .5f, C_SOLID, .55f)},
     {mk("Comet fan", G_FAN, 10, .9f, .1f, C_COMET, .33f, .6f), mk("Sheet stack", G_SHEET, 4, .9f, .6f, C_GRADIENT, .6f, .83f), mk("Rings", G_RINGS, 3, .85f, .5f, C_SOLID, .33f), mk("Zigzag", G_ZIGZAG, 4, .9f, .6f, C_GRADIENT, 0, .15f), mk("Rose", G_ROSE, 5, .8f, .5f, C_RAINBOW, 0), mk("Beam wall", G_GRID, 8, .9f, .7f, C_ALTERNATE, .33f, .83f), mk("Spokes", G_PROP, 2, .8f, 1, C_ALTERNATE, 0, .6f), mk("Swirl", G_RADAR, 3, .8f, .6f, C_GRADIENT, .33f, .5f)},
     {mk("White fan", G_FAN, 6, .85f, .5f, C_SOLID, 0, 0, 0), mk("White sheet", G_SHEET, 1, .95f, .3f, C_SOLID, 0, 0, 0), mk("Split tunnel", G_TUNNEL, 1, .8f, .5f, C_HALF, 0), mk("Comet wave", G_WAVE, 2, .95f, .5f, C_COMET, .5f, .8f), mk("Lissajous", G_LISSA, 2, .75f, .8f, C_RAINBOW, 0), mk("White ring", G_ORBIT, 8, .8f, 1, C_SOLID, 0, 0, 0), mk("Spiral", G_SPIRAL, 5, .8f, .5f, C_RAINBOW, 0), mk("Boxes", G_BOXTUNNEL, 2, .9f, .5f, C_SOLID, .83f)}};
    const Clip p2[ROWS][COLS] = {
     {mk("Fan 5", G_FAN, 5, .8f, .3f, C_SOLID, .33f, .6f, 1, .25f), mk("Sheet", G_SHEET, 1, .9f, .45f, C_SOLID, .6f, .6f, 1, .125f), mk("Tunnel", G_TUNNEL, 1, .75f, .3f, C_SOLID, .33f, .6f, 1, .25f), mk("Slow wave", G_WAVE, 3, .95f, .5f, C_SOLID, .5f, .6f, 1, .125f), mk("Triangle", G_POLY, 3, .7f, .2f, C_SOLID, .83f, .6f, 1, .125f), mk("Orbit 4", G_ORBIT, 4, .7f, .8f, C_SOLID, .33f, .6f, 1, .25f), mk("Fingers", G_FINGERS, 6, .85f, .8f, C_SOLID, .6f, .6f, 1, .5f), mk("Sparkle", G_SPARKLE, 6, .9f, .5f, C_SOLID, 0, 0, 0, .5f)},
     {mk("Fan breathe", G_FAN, 8, .9f, .9f, C_GRADIENT, .5f, .83f, 1, .25f), mk("Two sheets", G_SHEET, 2, .9f, .5f, C_ALTERNATE, .33f, .6f, 1, .125f), mk("Cone gap", G_CONE, 1, .75f, .35f, C_SOLID, .6f, .6f, 1, .5f), mk("Fast wave", G_WAVE, 5, .95f, .6f, C_GRADIENT, .6f, .85f, 1, .5f), mk("Square", G_POLY, 4, .7f, .3f, C_GRADIENT, 0, .1f, 1, .125f), mk("Orbit flat", G_ORBIT, 6, .9f, .05f, C_ALTERNATE, .33f, .6f, 1, .25f), mk("Finger run", G_FINGERS, 8, .9f, .9f, C_RAINBOW, 0, .6f, 1, 1), mk("Colour spark", G_SPARKLE, 8, .9f, .6f, C_RAINBOW, 0, .6f, 1, 1)},
     {mk("Fan alt", G_FAN, 8, .9f, .2f, C_ALTERNATE, 0, .6f, 1, .5f), mk("Rainbow sheet", G_SHEET, 1, .95f, .4f, C_RAINBOW, 0, .6f, 1, .125f), mk("Cone thirds", G_CONE, 3, .75f, .4f, C_ALTERNATE, .33f, .83f, 1, .25f), mk("Double wave", G_DOUBLEWAVE, 3, .95f, .5f, C_ALTERNATE, .5f, .83f, 1, .25f), mk("Star", G_STAR, 5, .75f, .7f, C_SOLID, .15f, .6f, 1, .125f), mk("Beam grid", G_GRID, 6, .85f, .4f, C_GRADIENT, .33f, .6f, 1, .125f), mk("Scissors", G_SCISSOR, 1, .9f, .5f, C_ALTERNATE, .33f, .6f, 1, .25f), mk("Rain", G_RAIN, 8, .9f, .5f, C_SOLID, .55f, .6f, 1, .5f)},
     {mk("Fan chase", G_FAN, 10, .9f, .1f, C_COMET, .33f, .6f, 1, 1), mk("Sheet stack", G_SHEET, 4, .9f, .6f, C_GRADIENT, .6f, .83f, 1, .125f), mk("Rings", G_RINGS, 3, .85f, .5f, C_SOLID, .33f, .6f, 1, .25f), mk("Zigzag", G_ZIGZAG, 4, .9f, .6f, C_GRADIENT, 0, .15f, 1, .25f), mk("Rose", G_ROSE, 5, .8f, .5f, C_RAINBOW, 0, .6f, 1, .125f), mk("Beam wall", G_GRID, 8, .9f, .7f, C_ALTERNATE, .33f, .83f, 1, .25f), mk("Propeller", G_PROP, 2, .8f, 1, C_ALTERNATE, 0, .6f, 1, .25f), mk("Radar", G_RADAR, 3, .8f, .6f, C_GRADIENT, .33f, .5f, 1, .25f)},
     {mk("White fan", G_FAN, 6, .85f, .5f, C_SOLID, 0, 0, 0, .25f), mk("White sheet", G_SHEET, 1, .95f, .3f, C_SOLID, 0, 0, 0, .125f), mk("Hue tunnel", G_TUNNEL, 1, .8f, .5f, C_HALF, 0, .6f, 1, .125f), mk("Chase wave", G_WAVE, 2, .95f, .5f, C_COMET, .5f, .8f, 1, .5f), mk("Lissajous", G_LISSA, 2, .75f, .8f, C_RAINBOW, 0, .6f, 1, .125f), mk("Orbit white", G_ORBIT, 8, .8f, 1, C_SOLID, 0, 0, 0, .5f), mk("Spiral", G_SPIRAL, 5, .8f, .5f, C_RAINBOW, 0, .6f, 1, .5f), mk("Box tunnel", G_BOXTUNNEL, 2, .9f, .5f, C_SOLID, .83f, .6f, 1, .25f)}};
    for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) { v[r * COLS + c] = p1[r][c]; v[(ROWS + r) * COLS + c] = p2[r][c]; }      // page 1 is still, page 2 moves
    return v;
}
} // namespace deck
