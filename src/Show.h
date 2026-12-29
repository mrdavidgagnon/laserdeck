// The show engine: what is playing, tempo, FX, knobs, and the picture for each zone.
#pragma once
#include "Clips.h"
#include "Fx.h"

namespace deck {
enum Tweak { TW_SIZE, TW_POSX, TW_POSY, TW_ANGLE, TW_SPEED, TW_HUE, TW_WHITE, TW_WIDTH, TW_COUNT };
inline const char* tweakName(int i) { static const char* n[] = {"SIZE", "POS X", "POS Y", "ANGLE", "SPEED", "HUE", "WHITE", "WIDTH"}; return n[i]; }
inline float tweakDefault(int i) { static const float d[] = {.5f, .5f, .5f, .5f, .5f, 0, 0, 1}; return d[i]; }
enum Spread { SP_PHASE, SP_POS, SP_ANGLE, SP_COLOUR, SP_COUNT };
inline const char* spreadName(int i) { static const char* n[] = {"PHASE", "FAN OUT", "TWIST", "COLOUR"}; return n[i]; }
enum LaserMode { LM_SAME, LM_MIRROR, LM_ALTERNATE, LM_RUN, LM_COUNT };
inline const char* laserModeName(int i) { static const char* n[] = {"SAME", "MIRROR", "ALTERNATE", "RUN"}; return n[i]; }
enum LaunchMode { LAUNCH_LAYER, LAUNCH_SOLO, LAUNCH_FLASH };
enum ZoneMode { ZM_CLIP, ZM_EACH, ZM_ACROSS };
inline const char* zoneModeName(int i) { static const char* n[] = {"As clip", "Each zone", "Across"}; return n[i]; }
enum Palette { PAL_CLIP, PAL_RED, PAL_GREEN, PAL_BLUE, PAL_RAINBOW, PAL_WHITE, PAL_MAGENTA, PAL_YELLOW, PAL_CYAN, PAL_ORANGE, PAL_COUNT };
inline Col paletteCol(int p) { static const Col c[] = {{1, 1, 1}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 1}, {1, 1, 1}, {1, 0, 1}, {1, 1, 0}, {0, 1, 1}, {1, .35f, 0}}; return c[p]; }
inline const char* paletteName(int p) { static const char* n[] = {"CLIP", "RED", "GREEN", "BLUE", "RAINBOW", "WHITE", "MAGENTA", "YELLOW", "CYAN", "ORANGE"}; return n[p]; }

struct PadState { float level = 0, target = 0, phase = 0; bool queued = false; double order = 0, from = 0; };
struct ZoneRef { int laser = 0, bit = 0, zone = 0; };       // bit: laser * 4 + n. zone: index in that laser's list. Listed left to right.

class Show {
public:
    std::vector<Clip> clips = factoryClips();
    std::vector<PadState> pads = std::vector<PadState>(PAGES * ROWS * COLS);
    std::vector<ZoneRef> zones = {{0, 0, 0}, {1, 4, 0}, {2, 8, 0}, {3, 12, 0}};
    int page = 0, launch = LAUNCH_LAYER, palette = PAL_CLIP, laserMode = LM_SAME, zoneMode = ZM_CLIP;
    bool quantize = false, blackout = false, lock = true;     // lock: clips and FX follow the tempo
    float bpm = 120, master = 0, fade = .08f;         // fade: 0..1 -> 0..4 s
    double beat = 0, freeBeat = 0, fxFree = 0;
    std::vector<FxDef> bank = factoryFx(); int slot[SLOTS];
    float fx[SLOTS] = {}; bool fxOn[SLOTS], fxFlash[SLOTS] = {}, fxDouble[SLOTS] = {};
    float tweak[TW_COUNT], spread[SP_COUNT] = {};
    bool laserOn[LASERS]; float laserLevel[LASERS];

    Show() {
        std::copy(FACTORY_SLOTS, FACTORY_SLOTS + SLOTS, slot);
        for (auto& b : fxOn) b = true;
        for (auto& b : laserOn) b = true;
        for (auto& l : laserLevel) l = 1;
        resetTweaks();
    }
    void resetTweaks() { for (int i = 0; i < TW_COUNT; i++) tweak[i] = tweakDefault(i); for (auto& s : spread) s = 0; }

    static int idx(int page, int row, int col) { return page * ROWS * COLS + row * COLS + col; }
    bool playing(int i) const { return pads[i].target > 0; }
    double clock() const { return lock ? beat : freeBeat; }
    double fxClock() const { return lock ? beat * speedMultiplier() : fxFree; }      // the SPEED knob drives this one
    const FxDef& fxDef(int s) const { return bank[slot[s]]; }

    void press(int i, bool flash = false) {
        if (!clips[i].used) return;
        PadState& p = pads[i];
        if (flash || launch == LAUNCH_FLASH) { start(i); p.level = 1; return; }
        if (p.queued) { p.queued = false; return; }
        if (p.target > 0) { p.target = 0; return; }
        if (quantize) p.queued = true; else start(i);
    }
    void release(int i, bool flash = false) { if (flash || launch == LAUNCH_FLASH) { pads[i].target = 0; pads[i].level = 0; } }
    void stopColumn(int col) { for (size_t i = col; i < pads.size(); i += COLS) { pads[i].target = 0; pads[i].queued = false; } }
    void stopAll() { for (auto& p : pads) { p.target = 0; p.queued = false; } }

    // Each tap is a beat. From the third tap the tempo follows and everything locks to it.
    void tap(double now) {
        if (now - lastTap > 2.0) taps.clear();
        lastTap = now; taps.push_back(now);
        if (taps.size() > 8) taps.erase(taps.begin());
        if (taps.size() >= 3) { setBpm(60.0 * (taps.size() - 1) / (taps.back() - taps.front())); lock = true; }
        beat = std::round(beat);
    }
    void resync() { beat = 0; for (auto& p : pads) { p.phase = 0; p.from = 0; } }
    void setBpm(float b) { bpm = clampf(b, 40, 220); }

    float fxAmount(int i) const { return (fxFlash[i] ? 1.f : fxOn[i] ? fx[i] : 0.f) * bank[slot[i]].depth; }
    float speedMultiplier() const { float e = tweak[TW_SPEED] * 4 - 2; return std::pow(2.f, lock ? std::round(e) : e); }   // locked: 1/4, 1/2, 1, 2, 4

    void update(double dt) {
        dt = std::min(dt, .1);
        double before = beat;
        beat += dt * bpm / 60.0; freeBeat += dt * 2; fxFree += dt * 2 * speedMultiplier();            // free running = as if at 120
        if (std::floor(beat) != std::floor(before)) for (size_t i = 0; i < pads.size(); i++) if (pads[i].queued) { pads[i].queued = false; start((int)i); }
        const float step = fade < .02f ? 1.f : (float)dt / (fade * 4.f), speed = speedMultiplier();
        for (size_t i = 0; i < pads.size(); i++) {
            PadState& p = pads[i];
            p.level = p.level < p.target ? std::min(p.target, p.level + step) : std::max(p.target, p.level - step);
            if (p.level <= 0) continue;
            if (lock) p.phase = (float)std::fmod((beat - p.from) * clips[i].cyclesPerBeat(bpm) * speed, 4096.0);     // computed from the beat, so it can never drift
            else p.phase = std::fmod(p.phase + (float)dt * clips[i].cyclesPerSecond(120) * speed, 4096.f);
        }
        for (int s = 0; s < SLOTS; s++) {                       // spin, scroll and the like: glide to where the beat says they should be, and home when the fader is down
            const FxDef& f = fxDef(s); float want = 0; const float a = fxAmount(s);
            const bool run = fxRuns(f.type) && a > .01f; if (run) want = (float)fract((float)std::fmod(fxClock() * f.rate * std::pow(2.f, std::floor(std::min(.999f, a) * 4) - 1) * (fxDouble[s] ? 2 : 1) * (f.reverse ? -1 : 1), 1024.0));
            float d = want - angle[s]; d -= std::round(d); angle[s] = !run && std::fabs(d) < .002f ? 0 : fract(angle[s] + d * std::min(1.f, (float)dt * 14));
        }
    }

    // What to draw in one zone right now, in that zone's own -1..1 space.
    Frame render(const ZoneRef& z) const {
        Frame out;
        if (blackout || z.laser < 0 || z.laser >= LASERS || !laserOn[z.laser] || laserLevel[z.laser] <= 0) return out;
        std::vector<int> live;
        for (size_t i = 0; i < pads.size(); i++) if (pads[i].level > 0 && (clips[i].zones >> z.bit & 1)) live.push_back((int)i);
        std::sort(live.begin(), live.end(), [&](int a, int b) { return pads[a].order < pads[b].order; });
        for (int i : live) {
            const Clip& c = clips[i]; int n = 0, me = 0; for (auto& q : zones) if ((c.zones >> q.bit & 1) && laserOn[q.laser]) { if (q.bit == z.bit) me = n; n++; }
            n = std::max(1, n); const bool across = n > 1 && (zoneMode == ZM_ACROSS || (zoneMode == ZM_CLIP && c.span));
            Frame f = generate(c, pads[i].phase + (across ? 0 : spread[SP_PHASE] * me / n));
            for (auto& p : f) for (auto& k : p.c) k = k * pads[i].level;
            applyLooks(f, z.laser, me, n, across);
            if (across) for (auto& p : f) for (auto& v : p.p) v.x = (v.x + 1) * n - 2 * me - 1;      // this zone's slice of the wide picture
            for (auto& p : f) out.push_back(std::move(p));
        }
        return out;
    }
    Frame render(int L) const { for (auto& z : zones) if (z.laser == L) return render(z); return {}; }

private:
    std::vector<double> taps; double lastTap = -10, orderSeq = 0; float angle[SLOTS] = {};

    void start(int i) {
        if (launch == LAUNCH_SOLO) { for (size_t j = 0; j < pads.size(); j++) if ((int)j != i) pads[j].target = 0; }
        else if (launch == LAUNCH_LAYER) for (size_t j = i % COLS; j < pads.size(); j += COLS) if ((int)j != i) pads[j].target = 0;
        pads[i].target = 1; pads[i].order = ++orderSeq;
        if (pads[i].level <= 0) { pads[i].phase = 0; pads[i].from = std::floor(beat); }
    }

    // me of n: this zone's place among the zones the clip plays in. When a picture
    // runs across zones it must move as one, so only brightness differs per zone.
    void applyLooks(Frame& f, int L, int me, int n, bool across) const {
        const float b = (float)std::fmod(clock(), 65536.0), k = across ? 0 : me - (n - 1) * .5f;
        float bright = laserLevel[L];
        if (laserMode == LM_ALTERNATE && ((int)std::floor(b) + me) % 2) bright = 0;
        if (laserMode == LM_RUN && (int)std::floor(b * 2) % n != me) bright = 0;

        const float flip = laserMode == LM_MIRROR && k > 0 ? -1.f : 1.f;
        const float ang = ((tweak[TW_ANGLE] - .5f) + spread[SP_ANGLE] * k * .25f) * PI2, ca = std::cos(ang), sa = std::sin(ang), zoom = tweak[TW_SIZE] * 2;
        const float ox = (tweak[TW_POSX] - .5f) * 2 + flip * spread[SP_POS] * k * .4f, oy = (tweak[TW_POSY] - .5f) * 2, hue = tweak[TW_HUE] + (across ? 0 : spread[SP_COLOUR] * (float)me / n), white = tweak[TW_WHITE];
        for (auto& p : f) for (size_t i = 0; i < p.p.size(); i++) {
            Col& c = p.c[i]; V2& v = p.p[i];
            if (palette == PAL_RAINBOW) c = hsv(v.x * .5f + .5f, 1, c.peak()); else if (palette != PAL_CLIP) c = paletteCol(palette) * c.peak();
            if (hue > .001f) c = hueShift(c, hue);
            if (white > .001f) { float pk = c.peak(); c = mix(c, {pk, pk, pk}, white); }
            v.x *= zoom; v.y *= zoom;
        }
        for (int s = 0; s < SLOTS && bright > .001f; s++) { const float a = fxAmount(s); if (a > .01f || angle[s] > .002f) applyFx(f, s, a, (float)std::fmod(fxClock(), 65536.0), me, n, across, bright); }
        if (bright <= .001f) { f.clear(); return; }
        for (auto& p : f) for (size_t i = 0; i < p.p.size(); i++) {
            V2& v = p.p[i]; p.c[i] = p.c[i] * bright; const float x = v.x * flip, y = v.y;
            v.x = (x * ca - y * sa * flip) * tweak[TW_WIDTH] + ox; v.y = x * sa * flip + y * ca + oy;
        }
    }

    void applyFx(Frame& f, int s, float a, float b, int me, int n, bool across, float& bright) const {
        const FxDef& d = fxDef(s); float rate = d.rate * (fxDouble[s] ? 2.f : 1.f); const float real = (lock ? bpm : 120.f) / 60.f * speedMultiplier();
        if (d.type == FX_CHASE || d.type == FX_BEATFADE || d.type == FX_WHITEHIT || d.type == FX_HUESTEP) while (rate * real > 12.f) rate /= 2;       // nothing flashes above 12 a second
        const float dir = d.reverse ? -1.f : 1.f, base = b * rate * dir, lag = across ? 0 : d.offset * me + spread[SP_PHASE] * me / n, t = base - lag, S = std::sin(t * PI2), C = std::cos(t * PI2), up = fract(d.reverse ? -t : t), run = angle[s] - lag * clampf(a * 8, 0, 1);
        auto each = [&](auto fn) { for (auto& p : f) for (size_t i = 0; i < p.p.size(); i++) fn(p.p[i], p.c[i]); };
        auto turn = [&](float r) { const float c = std::cos(r), q = std::sin(r); each([&](V2& v, Col&) { v = {v.x * c - v.y * q, v.x * q + v.y * c}; }); };
        const int step = (int)std::floor(t);
        switch (d.type) {
        case FX_STROBE: { float r = d.rate * (fxDouble[s] ? 2 : 1) * std::pow(2.f, std::floor(std::min(.999f, a) * 3)); while (r > .001f && r * real > 12.f) r /= 2; if (fract(b * r) > .4f) bright = 0; break; }   // never above 12 a second
        case FX_CHASE: bright *= lerpf(1, std::max(0.f, 1 - fract(base * dir - dir * (float)me / n) * 2.5f), a); break;
        case FX_BEATFADE: bright *= lerpf(1, (1 - up) * (1 - up), a); break;
        case FX_DIM: bright *= 1 - a; break;
        case FX_SPIN: turn(run * PI2); break;
        case FX_ROCK: turn(a * S * PI2 * .25f); break;
        case FX_VWAVE: each([&](V2& v, Col&) { v.y += a * .45f * std::sin((v.x * .5f * d.detail + t) * PI2); }); break;
        case FX_HWAVE: each([&](V2& v, Col&) { v.x += a * .45f * std::sin((v.y * .5f * d.detail + t) * PI2); }); break;
        case FX_RIPPLE: each([&](V2& v, Col&) { float r = std::hypot(v.x, v.y), k = 1 + a * .4f * std::sin((r * d.detail - t) * PI2); v.x *= k; v.y *= k; }); break;
        case FX_PULSE: { float k = 1 - .8f * a * (1 - up) * (1 - up); each([&](V2& v, Col&) { v.x *= k; v.y *= k; }); break; }
        case FX_BREATHE: { float k = 1 - .45f * a * (1 - C); each([&](V2& v, Col&) { v.x *= k; v.y *= k; }); break; }
        case FX_SCALE: { float k = 1 - .95f * a; each([&](V2& v, Col&) { v.x *= k; v.y *= k; }); break; }
        case FX_WANDER: { float x = a * .7f * noise1(t, 1 + s), y = a * .7f * noise1(t + 50, 2 + s); each([&](V2& v, Col&) { v.x += x; v.y += y; }); break; }
        case FX_JUMP: { const int q = step + (across ? 0 : (int)(d.offset * 100) * me * 13); float x = a * .8f * (hash1(q * 3 + 11) * 2 - 1), y = a * .8f * (hash1(q * 5 + 77) * 2 - 1); each([&](V2& v, Col&) { v.x += x; v.y += y; }); break; }
        case FX_SHAKE: { float x = a * .12f * noise1(t * 12, 5 + s), y = a * .12f * noise1(t * 12 + 90, 6 + s); each([&](V2& v, Col&) { v.x += x; v.y += y; }); break; }
        case FX_SWAY: each([&](V2& v, Col&) { v.x += a * .7f * S; }); break;
        case FX_BOUNCE: { float y = a * .8f * std::fabs(std::sin(t * PI2 * .5f)); each([&](V2& v, Col&) { v.y -= y; }); break; }
        case FX_CIRCLE: each([&](V2& v, Col&) { v.x += a * .5f * C; v.y += a * .5f * S; }); break;
        case FX_SQUASH: { float k = 1 - a * .5f * (1 - C); each([&](V2& v, Col&) { v.x *= k; }); break; }
        case FX_TURN: { float k = lerpf(1, C, a); each([&](V2& v, Col&) { v.x *= k; }); break; }
        case FX_RAINBOW: each([&](V2& v, Col& c) { c = mix(c, hsv(v.x * d.detail + t, 1, c.peak()), a); }); break;
        case FX_HUESTEP: each([&](V2&, Col& c) { c = mix(c, hueShift(c, .37f * step), a); }); break;
        case FX_WHITEHIT: { float k = a * (1 - up) * (1 - up); each([&](V2&, Col& c) { float p = c.peak(); c = mix(c, {p, p, p}, k); }); break; }
        case FX_UPDOWN: each([&](V2& v, Col&) { v.y += a * .7f * S; }); break;
        case FX_SCROLLV: scroll(f, -run * 2, clampf(a * 8, 0, 1), true); break;
        case FX_SCROLLH: scroll(f, run * 2, clampf(a * 8, 0, 1), false); break;
        case FX_ZOOM: {             // two copies, half a trip apart, fading in small and out large
            const float m = clampf(a * 8, 0, 1); if (a <= .01f) break; Frame all;
            for (int i = 0; i < 2; i++) { const float z = fract(run + i * .5f), k = lerpf(1, .05f + 1.2f * z, m), g = std::min(1.f, z * 3) * std::min(1.f, (1 - z) * 4), w = i ? g * m : lerpf(1, g, m); if (w < .01f) continue; Frame q = f; for (auto& p : q) { for (auto& v : p.p) { v.x *= k; v.y *= k; } for (auto& c : p.c) c = c * w; } for (auto& p : q) all.push_back(std::move(p)); }
            f.swap(all); break; }
        case FX_LEVELS: each([&](V2& v, Col&) { v.y *= 1 - a * (.5f - .5f * std::sin((v.x * .5f * d.detail + t) * PI2)); }); break;
        case FX_COMET: { const int dots = (int)f.size(); int e = 0; for (auto& p : f) { const int m = (int)p.p.size(); for (int i = 0; i < m; i++) { const float q = fract((m > 1 ? (float)i / (m - 1) * .999f : (float)e / dots) - t), g = d.reverse ? 1 - q : q; p.c[i] = p.c[i] * lerpf(1, g * g, a); } e++; } break; }
        case FX_HUECYCLE: each([&](V2&, Col& c) { c = hueShift(c, run); }); break;
        case FX_CHOP: chop(f, a, t, d.detail); break;
        case FX_MIRROR: { Frame m = f; for (auto& p : m) { for (auto& v : p.p) v.x = -v.x; for (auto& c : p.c) c = c * std::min(1.f, a * 1.5f); } f.insert(f.end(), m.begin(), m.end()); break; }
        }
    }

    // Slides the picture and brings it back in at the other side, dimming near the edges so nothing pops.
    static void scroll(Frame& f, float by, float m, bool vertical) {
        Frame out;
        for (auto& p : f) {
            std::vector<int> cut; int was = 0; const int n = (int)p.p.size();
            for (int i = 0; i < n; i++) { float& v = vertical ? p.p[i].y : p.p[i].x; const float w = v + by; const int side = (int)std::floor((w + 1) * .5f); v = w - side * 2; if (i && side != was) cut.push_back(i); was = side; p.c[i] = p.c[i] * lerpf(1, clampf((1 - std::fabs(v)) * 7, 0, 1), m); }
            if (p.raw || cut.empty()) { for (int i : cut) p.c[i] = Col(); out.push_back(std::move(p)); continue; }
            cut.push_back(n); int from = 0; for (int to : cut) { if (to - from > 1) { Path q; q.p.assign(p.p.begin() + from, p.p.begin() + to); q.c.assign(p.c.begin() + from, p.c.begin() + to); out.push_back(std::move(q)); } from = to; }
        }
        f.swap(out);
    }
    static void chop(Frame& f, float a, float t, float detail) {
        Frame out; int dotN = 0; const int want = std::max(1, (int)std::lround(detail)); const float keep = 1 - .7f * a;
        for (auto& p : f) {
            if (p.raw) { const int n = (int)p.p.size(); for (int i = 0; i < n; i++) if (fract((float)i / n * want - t) >= keep) p.c[i] = Col(); out.push_back(std::move(p)); continue; }
            if (p.dot()) { if (fract(dotN++ * .5f + std::floor(t) * .5f) < .25f || a < .33f) out.push_back(p); else { Path q = p; q.c[0] = q.c[0] * (1 - a); if (a < .95f) out.push_back(q); } continue; }
            const int n = (int)p.p.size() - 1, dashes = std::max(1, std::min(want, n / 4));
            Path cur; auto flush = [&] { if (cur.p.size() > 1) out.push_back(cur); cur = Path(); };
            for (int i = 0; i <= n; i++) { if (fract((float)i / n * dashes - t) < keep) { cur.p.push_back(p.p[i]); cur.c.push_back(p.c[i]); } else flush(); }
            flush();
        }
        f.swap(out);
    }
};
} // namespace deck
