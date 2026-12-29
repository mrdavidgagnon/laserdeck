#include "../src/Apc40.h"
#include "../src/Guard.h"
#include <cstdio>
#include <random>
using namespace deck;
int fails = 0, checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
using M = Apc40::Msg;

// independent oracle: walk the line in tiny steps against the raw rectangles
static bool litSomewhereBad(const std::vector<Zone>& z, GPoint a, GPoint b) {
    int n = std::max(1, (int)(std::hypot(b.x - a.x, b.y - a.y) * 4));
    for (int i = 0; i <= n; i++) { float t = (float)i / n, x = a.x + (b.x - a.x) * t, y = a.y + (b.y - a.y) * t; bool safe = false;
        for (auto& k : z) { bool in = x >= k.x && x <= k.x + k.w && y >= k.y && y <= k.y + k.h; if (in && k.danger) return true; if (in && !k.danger) safe = true; }
        if (!safe) return true; }
    return false;
}
int main() {
    { // guard basics
        ZoneGuard g; std::vector<GPoint> p{{400, 400, 255, 0, 0}}; g.apply(p, 0); CHECK(p[0].r == 0);          // no zones = dark
        g.zones = {{false, 0, 0, 800, 800}}; p = {{400, 400, 255, 0, 0}, {401, 400, 255, 0, 0}}; CHECK(g.apply(p, 0) == 1 && p[1].r == 255);
        p = {{0, 0, 9, 0, 0}, {800, 800, 9, 0, 0}}; CHECK(g.apply(p, 0) == 1 && p[1].r == 9);
        g.zones.push_back({true, 300, 300, 200, 200});
        p = {{99, 400, 255, 0, 0}, {100, 400, 255, 0, 0}, {700, 400, 255, 0, 0}}; g.apply(p, 0); CHECK(p[1].r == 255 && p[2].r == 0); // jumps over the danger zone
        p = {{NAN, 400, 255, 0, 0}, {100, 100, 255, 0, 0}}; g.apply(p, 0); CHECK(p[0].r == 0 && p[1].r == 0);
        g.zones = {{false, 0, 0, 200, 800}, {false, 600, 0, 200, 800}};
        p = {{100, 100, 9, 0, 0}, {700, 100, 9, 0, 0}}; g.apply(p, 0); CHECK(p[1].r == 0);                       // gap between two safe zones
    }
    { // fuzz: colour delayed by lag, frames back to back, as the wire sees it
        std::mt19937 rng(7); auto R = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
        long lit = 0, bad = 0, before = 0;
        for (int it = 0; it < 4000; it++) {
            ZoneGuard g; int ns = 1 + rng() % 2, nd = rng() % 4, lag = rng() % 12;
            for (int i = 0; i < ns; i++) g.zones.push_back({false, R(-50, 400), R(-50, 400), R(50, 700), R(50, 700)});
            for (int i = 0; i < nd; i++) g.zones.push_back({true, R(0, 700), R(0, 700), R(5, 300), R(5, 300)});
            std::vector<GPoint> wire; std::vector<std::vector<GPoint>> frames(2);
            for (auto& f : frames) { float x = R(0, 800), y = R(0, 800); int n = 20 + rng() % 200; for (int i = 0; i < n; i++) { bool jump = rng() % 30 == 0; x = clampf(x + (jump ? R(-400, 400) : R(-8, 8)), 0, 800); y = clampf(y + (jump ? R(-400, 400) : R(-8, 8)), 0, 800); f.push_back({x, y, 200, 0, 0}); }
                before += n; g.apply(f, lag); wire.insert(wire.end(), f.begin(), f.end()); }
            for (size_t i = lag; i < wire.size(); i++) if (wire[i - lag].r > 0) { lit++; if (litSomewhereBad(g.zones, wire[i ? i - 1 : 0], wire[i])) bad++; }
        }
        printf("guard fuzz: %ld points in, %ld lit on the wire, %ld in a forbidden place\n", before, lit, bad); CHECK(bad == 0); CHECK(lit > 10000);
    }
    { // every generator, every FX, finite and in range
        Show s; for (int g = 0; g < G_COUNT; g++) for (int n = 1; n <= 12; n++) for (int cm = 0; cm < C_COUNT; cm++) for (float t = 0; t < 3; t += .37f) { Clip c = mk("x", g, n, 1, t / 3, cm, .2f); for (auto& p : generate(c, t)) { CHECK(p.p.size() == p.c.size() && !p.p.empty()); for (size_t i = 0; i < p.p.size(); i++) CHECK(std::isfinite(p.p[i].x) && std::fabs(p.p[i].x) < 2.1f && std::fabs(p.p[i].y) < 2.1f && p.c[i].peak() <= 1.001f && p.c[i].peak() >= 0); } }
        for (int f = 0; f < BANK; f++) for (int sp = 0; sp < 2; sp++) { Show q; q.press(3); q.press(0); q.slot[0] = f; q.fx[0] = .8f; q.zoneMode = sp ? ZM_ACROSS : ZM_EACH; size_t lit = 0; for (int i = 0; i < 300; i++) { q.update(.016); for (int L = 0; L < 4; L++) for (auto& p : q.render(L)) { lit++; for (auto& v : p.p) CHECK(std::isfinite(v.x) && std::isfinite(v.y)); } } CHECK(lit > 0); }
    }
    { // page 1 is still, page 2 moves, and every shape can do both
        Show s; for (int i = 0; i < 40; i++) { CHECK(s.clips[i].used && !s.clips[i].moves()); CHECK(s.clips[40 + i].used && s.clips[40 + i].moves()); CHECK(s.clips[i].gen == s.clips[40 + i].gen); }
        for (int p = 0; p < 80; p++) { float d = 0; Frame a = generate(s.clips[p], .13f); for (float t : {.3f, .55f, .8f}) { Frame b = generate(s.clips[p], t); d += a.size() != b.size(); for (size_t i = 0; i < a.size() && i < b.size(); i++) for (size_t k = 0; k < a[i].p.size() && k < b[i].p.size(); k++) d += std::fabs(a[i].p[k].x - b[i].p[k].x) + std::fabs(a[i].p[k].y - b[i].p[k].y) + std::fabs(a[i].c[k].g - b[i].c[k].g); } CHECK(p < 40 ? d == 0 : d > .2f); }
        for (int g = 0; g < G_COUNT; g++) for (int n = 1; n <= 12; n++) for (int cm = 0; cm < C_COUNT; cm++) for (float t = 0; t < 3; t += .37f) { Clip c = mk("x", g, n, 1, t / 3, cm, .2f, .6f, 1, .5f); for (auto& p : generate(c, t)) for (size_t i = 0; i < p.p.size(); i++) CHECK(std::isfinite(p.p[i].x) && std::fabs(p.p[i].x) < 2.1f && std::fabs(p.p[i].y) < 2.1f && p.c[i].peak() <= 1.001f); }
    }
    { // still clips are still: with the FX down nothing changes over time, whatever the knobs, palette or tempo do. With an FX up it does
        auto same = [](const Frame& a, const Frame& b) { if (a.size() != b.size()) return false; for (size_t i = 0; i < a.size(); i++) { if (a[i].p.size() != b[i].p.size()) return false; for (size_t k = 0; k < a[i].p.size(); k++) if (std::fabs(a[i].p[k].x - b[i].p[k].x) + std::fabs(a[i].p[k].y - b[i].p[k].y) + std::fabs(a[i].c[k].r - b[i].c[k].r) + std::fabs(a[i].c[k].g - b[i].c[k].g) + std::fabs(a[i].c[k].b - b[i].c[k].b) > 1e-5f) return false; } return true; };
        for (int lock = 0; lock < 2; lock++) for (int g = 0; g < G_COUNT; g++) for (int cm = 0; cm < C_COUNT; cm++) for (int pal : {0, 1, 4}) { Show q; q.lock = lock; q.clips[0] = mk("x", g, 5, .8f, .5f, cm, .2f); q.palette = pal; q.tweak[TW_SPEED] = .8f; q.spread[SP_PHASE] = .5f; q.press(0); for (int i = 0; i < 60; i++) q.update(.016); Frame a = q.render(1); CHECK(!a.empty()); for (int i = 0; i < 40; i++) { q.update(.0173); CHECK(same(a, q.render(1))); } }
        for (int f = 0; f < BANK; f++) { Show q; q.clips[0] = mk("x", G_WAVE, 3, .8f, .5f, C_GRADIENT, .2f, .5f); q.slot[0] = f; q.press(0); for (int i = 0; i < 60; i++) q.update(.016); Frame rest = q.render(1); q.fx[0] = .7f; for (int i = 0; i < 20; i++) q.update(.016); Frame a = q.render(1); int moved = 0; for (int i = 0; i < 100; i++) { q.update(.016); moved += !same(a, q.render(1)); } const int ty = q.bank[f].type; const bool holds = ty == FX_DIM || ty == FX_SCALE || ty == FX_MIRROR; if (holds) CHECK(moved == 0 && !same(a, rest)); else CHECK(moved > 10); q.fx[0] = 0; for (int i = 0; i < 90; i++) q.update(.016); CHECK(same(rest, q.render(1))); }     // and lets go cleanly
        for (int ty : {FX_WHITEHIT, FX_HUESTEP, FX_BEATFADE}) { Show q; q.setBpm(220); q.clips[0] = mk("x", G_FAN, 1, .8f, 0, C_SOLID, .3f); q.press(0); q.slot[0] = 0; q.bank[0].type = ty; q.bank[0].rate = 4; q.fxDouble[0] = true; q.tweak[TW_SPEED] = 1; q.fx[0] = 1; for (int i = 0; i < 400; i++) q.update(.002); int hits = 0; float was = 0, before = 0; for (int i = 0; i < 5000; i++) { q.update(.002); Frame r = q.render(0); float v = r.empty() ? 0 : ty == FX_BEATFADE ? r[0].c[0].g : ty == FX_WHITEHIT ? r[0].c[0].b : r[0].c[0].r * 3 + r[0].c[0].b; if (ty == FX_HUESTEP ? std::fabs(v - was) > 1e-4f : v - was > .3f) hits++; before = was; was = v; } (void)before; CHECK(hits <= 125 && hits > 5); }
    }
    { // engine
        Show s; s.press(0); CHECK(s.playing(0)); s.press(8); CHECK(!s.playing(0) && s.playing(8)); s.press(1); CHECK(s.playing(8) && s.playing(1));
        s.launch = LAUNCH_SOLO; s.press(2); CHECK(!s.playing(8) && !s.playing(1) && s.playing(2)); s.press(2); CHECK(!s.playing(2));
        s.launch = LAUNCH_LAYER; s.quantize = true; s.beat = .5; s.press(5); CHECK(!s.playing(5) && s.pads[5].queued); for (int i = 0; i < 20; i++) s.update(.016); CHECK(s.playing(5));
        for (int i = 0; i < 60; i++) s.update(.016); CHECK(!s.render(0).empty()); s.blackout = true; for (int L = 0; L < 4; L++) CHECK(s.render(L).empty());
        s.blackout = false; s.laserOn[2] = false; CHECK(s.render(2).empty() && !s.render(1).empty());
        Show t; for (int i = 0; i < 5; i++) t.tap(10 + i * .5); CHECK(std::fabs(t.bpm - 120) < .5f); for (int i = 0; i < 5; i++) t.tap(20 + i * .4); CHECK(std::fabs(t.bpm - 150) < .5f);
        // strobe never faster than 12 Hz
        for (float bpm : {60.f, 128.f, 174.f, 220.f}) { Show q; q.setBpm(bpm); q.press(0); q.fx[0] = 1; q.fxDouble[0] = true; q.bank[0].rate = 4; int on = 0; bool was = false; for (int i = 0; i < 5000; i++) { q.update(.002); bool l = !q.render(0).empty(); if (l && !was) on++; was = l; } CHECK(on <= 121); CHECK(on > 20); }
        Show m; m.press(0); m.laserMode = LM_MIRROR; m.tweak[TW_POSX] = .5f; m.clips[0].gen = G_SHEET; m.clips[0].amount = .3f; m.tweak[TW_ANGLE] = .6f; for (int i = 0; i < 30; i++) m.update(.016);
        auto a = m.render(0), b = m.render(3); CHECK(std::fabs(a[0].p[0].x + b[0].p[0].x) < 1e-4f && std::fabs(a[0].p[0].y - b[0].p[0].y) < 1e-4f);
    }
    { // zones: across is one seamless picture, each is a copy, offline lasers close the gap
        Show s; s.clips[0] = mk("w", G_WAVE, 3, 1, .5f, C_SOLID, .3f); s.clips[0].span = true; s.press(0); for (int i = 0; i < 40; i++) s.update(.016);
        for (int i = 0; i < 3; i++) { auto a = s.render(s.zones[i]), b = s.render(s.zones[i + 1]); CHECK(a.size() == 1 && b.size() == 1); for (size_t k = 0; k < a[0].p.size(); k++) { CHECK(std::fabs(a[0].p[k].x - 2 - b[0].p[k].x) < 1e-3f); CHECK(std::fabs(a[0].p[k].y - b[0].p[k].y) < 1e-5f); } }
        auto l = s.render(s.zones[0]), r = s.render(s.zones[3]); CHECK(std::fabs(l[0].p.front().x + 1) < 1e-3f && std::fabs(r[0].p.back().x - 1) < 1e-3f);
        s.zoneMode = ZM_EACH; auto a = s.render(s.zones[0]), b = s.render(s.zones[2]); CHECK(std::fabs(a[0].p[5].x - b[0].p[5].x) < 1e-6f);
        s.zoneMode = ZM_ACROSS; s.zones.pop_back(); r = s.render(s.zones[2]); CHECK(std::fabs(r[0].p.back().x - 1) < 1e-3f);
        s.clips[0].zones = 0xF; CHECK(!s.render(s.zones[0]).empty() && s.render(s.zones[1]).empty());
    }
    { // tempo lock: clip loops stay on the beat for ten minutes of uneven frames, and an ILDA file is fitted to whole beats
        Show s; s.setBpm(128); { s.clips[0] = ildaClip("a.ild"); auto an = std::make_shared<IldaAnim>(); an->frames.resize(9); s.clips[0].anim = an; } s.press(0); s.clips[0].speed = .25f; for (int i = 0; i < 40000; i++) s.update(.012 + (i % 7) * .001); float want = fract((float)std::fmod(s.beat * .25, 1024.0)), d = fract(s.pads[0].phase) - want; d -= std::round(d); CHECK(std::fabs(d) < .002f);
        Clip c = ildaClip("x.ild"); auto an = std::make_shared<IldaAnim>(); an->frames.resize(100); c.anim = an; for (float bpm : {90.f, 128.f, 174.f}) { float L = 1 / c.cyclesPerBeat(bpm); CHECK(std::fabs(std::log2(L) - std::round(std::log2(L))) < 1e-4f && L >= .5f); }
        Show t; t.lock = false; t.tap(1); t.tap(1.5); CHECK(!t.lock); t.tap(2); CHECK(t.lock && std::fabs(t.bpm - 120) < .5f);
    }
    { // APC40 mk1
        Show s; Apc40 a(s); std::vector<M> out; a.send = [&](const M& m) { out.push_back(m); }; int arm = 0, stop = 0, line = 0; a.onArm = [&] { arm++; }; a.onStop = [&] { stop++; }; a.onLineup = [&] { line++; };
        a.connect(); CHECK((out[0] == M{0xF0, 0x47, 0x7F, 0x73, 0x60, 0, 4, 0x42, 1, 0, 0, 0xF7}));
        a.refresh(); auto last = [&](int st, int n) { int v = -1; for (auto& m : out) if (m[0] == st && m[1] == n) v = m[2]; return v; };
        CHECK(last(0x90, 0x35) == 5); a.receive({0x92, 0x36, 127}); CHECK(s.playing(Show::idx(0, 1, 2))); a.receive({0x82, 0x36, 0}); CHECK(s.playing(Show::idx(0, 1, 2)));
        a.refresh(); CHECK(last(0x92, 0x36) == 1 && last(0x92, 0x34) == 1); size_t n = out.size(); a.refresh(); CHECK(out.size() == n);
        a.receive({0x92, 0x34, 127}); CHECK(!s.playing(Show::idx(0, 1, 2)));
        a.receive({0xB3, 7, 127}); CHECK(s.fx[3] == 1); a.receive({0x93, 0x32, 127}); CHECK(s.fxAmount(3) == 0); a.receive({0x93, 0x31, 127}); CHECK(s.fxAmount(3) == 1); a.receive({0x83, 0x31, 127}); CHECK(s.fxAmount(3) == 0);
        a.receive({0xB0, 0x0E, 127}); CHECK(s.master == 0); a.receive({0xB0, 0x0E, 2}); a.receive({0xB0, 0x0E, 64}); CHECK(s.master > .49f);        // master pickup
        a.receive({0x90, 0x5D, 127}); CHECK(arm == 0); a.receive({0x90, 0x62, 127}); a.receive({0x90, 0x5D, 127}); CHECK(arm == 1); a.receive({0x90, 0x5C, 127}); CHECK(stop == 1); a.receive({0x90, 0x50, 127}); CHECK(line == 1);
        a.receive({0x94, 0x35, 127}); CHECK(s.playing(4)); a.receive({0x90, 0x5F, 127}); a.receive({0x84, 0x35, 0}); CHECK(!s.playing(4)); CHECK(s.page == 1);          // shift-flash released after page change
        a.receive({0x80, 0x62, 0}); a.receive({0xB0, 0x2F, 127}); CHECK(std::fabs(s.bpm - 119.5f) < .01f); a.receive({0xB0, 0x14, 65}); CHECK(s.tweak[4] == .5f);
    }
    printf("%d checks, %d failed\n", checks, fails); return fails != 0;
}
