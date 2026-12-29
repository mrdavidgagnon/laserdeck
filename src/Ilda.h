// Reads ILDA image files (.ild): formats 0, 1, 2, 4 and 5, 2D and 3D, indexed
// and true colour. Tolerates truncated and slightly broken files, never trusts
// the counts inside them.
#pragma once
#include "Core.h"
#include <cstring>
#include <fstream>
#include <memory>

namespace deck {
struct IldaAnim {
    std::string name, error;
    std::vector<Frame> frames;      // content space, y down
    Frame thumb;                    // small, for the pad
    std::vector<Frame> film;        // up to 48 of those, so the pad can play it
    int points = 0;                 // busiest frame, as stored
    bool ok() const { return !frames.empty(); }
};

namespace ilda {
inline std::vector<Col> defaultPalette() {
    std::vector<Col> p; auto add = [&](int r, int g, int b) { p.push_back({r / 255.f, g / 255.f, b / 255.f}); };
    for (int i = 0; i < 17; i++) add(255, std::min(255, i * 16), 0);
    for (int i = 7; i >= 0; i--) add(i * 32, 255, 0);
    for (int i = 1; i <= 7; i++) add(0, 255, i == 7 ? 255 : (int)(i * 36.45f));
    for (int i = 1; i <= 9; i++) add(0, 255 - (int)(i * 28.34f), 255);
    for (int i = 1; i <= 8; i++) add(std::min(255, i * 32), 0, 255);
    for (int i = 1; i <= 8; i++) add(255, std::min(255, i * 32), 255);
    for (int i = 7; i >= 1; i--) add(255, i * 32, i * 32);
    return p;
}
struct Pt { V2 v; Col c; bool blank; };

// Drops points that lie on a straight line between their neighbours (pad pictures only).
inline void simplify(Path& p, float eps) {
    const int n = (int)p.p.size(); if (n < 3) return;
    std::vector<char> keep(n, 0); keep[0] = keep[n - 1] = 1; std::vector<std::pair<int, int>> st{{0, n - 1}};
    while (!st.empty()) {
        auto [a, b] = st.back(); st.pop_back(); if (b - a < 2) continue;
        V2 A = p.p[a], B = p.p[b]; float dx = B.x - A.x, dy = B.y - A.y, L2 = dx * dx + dy * dy, worst = 0; int at = -1;
        for (int i = a + 1; i < b; i++) {
            float t = L2 > 1e-12f ? clampf(((p.p[i].x - A.x) * dx + (p.p[i].y - A.y) * dy) / L2, 0, 1) : 0;
            float d = std::hypot(p.p[i].x - A.x - t * dx, p.p[i].y - A.y - t * dy);
            Col m = mix(p.c[a], p.c[b], t), c = p.c[i]; float ce = std::max(std::fabs(m.r - c.r), std::max(std::fabs(m.g - c.g), std::fabs(m.b - c.b)));
            d = std::max(d, ce > .25f ? eps * (1 + ce) : 0);    // keep visible colour changes too
            if (d > worst) { worst = d; at = i; }
        }
        if (worst > eps && at > 0) { keep[at] = 1; st.push_back({a, at}); st.push_back({at, b}); }
    }
    Path q; for (int i = 0; i < n; i++) if (keep[i]) { q.p.push_back(p.p[i]); q.c.push_back(p.c[i]); } p = std::move(q);
}

inline Frame toFrame(const std::vector<Pt>& in, float eps) {
    Frame f; Path cur;
    auto flush = [&] {
        if (cur.p.empty()) return;
        float ext = 0; for (auto& v : cur.p) ext = std::max(ext, std::max(std::fabs(v.x - cur.p[0].x), std::fabs(v.y - cur.p[0].y)));
        if (ext < .004f) { Path d; d.p = {cur.p[0]}; d.c = {cur.c.back()}; f.push_back(std::move(d)); }   // the mirrors stood still: a beam
        else { Path q; for (size_t i = 0; i < cur.p.size(); i++) if (q.p.empty() || std::hypot(cur.p[i].x - q.p.back().x, cur.p[i].y - q.p.back().y) > 1e-4f) { q.p.push_back(cur.p[i]); q.c.push_back(cur.c[i]); } simplify(q, eps); if (q.p.size() > 1) f.push_back(std::move(q)); }
        cur = Path();
    };
    for (size_t i = 0; i < in.size(); i++) {
        if (in[i].blank || in[i].c.peak() < .01f) { flush(); continue; }
        if (cur.p.empty() && i > 0) { cur.p.push_back(in[i - 1].v); cur.c.push_back(in[i].c); }      // the lit line starts where the mirrors were
        cur.p.push_back(in[i].v); cur.c.push_back(in[i].c);
    }
    flush(); return f;
}
} // namespace ilda

inline std::shared_ptr<IldaAnim> loadIlda(const std::string& path, const std::string& name) {
    using namespace ilda;
    auto a = std::make_shared<IldaAnim>(); a->name = name;
    std::ifstream in(path, std::ios::binary | std::ios::ate); if (!in) { a->error = "cannot open the file"; return a; }
    const std::streamoff len = in.tellg(); if (len < 32) { a->error = "the file is empty"; return a; } if (len > (std::streamoff)64 << 20) { a->error = "the file is over 64 MB"; return a; }
    std::vector<unsigned char> d((size_t)len); in.seekg(0); in.read((char*)d.data(), len);
    std::vector<Col> pal = defaultPalette(); size_t o = 0, total = 0; int best = 0; std::vector<Pt> thumbPts; auto u16 = [&](size_t i) { return d[i] << 8 | d[i + 1]; };
    if (std::memcmp(d.data(), "ILDA", 4)) { a->error = "not an ILDA file"; return a; }
    while (o + 32 <= d.size() && !std::memcmp(&d[o], "ILDA", 4)) {
        const int fmt = d[o + 7]; size_t n = u16(o + 24); static const int sz[] = {8, 6, 3, 0, 10, 8};
        if (fmt > 5 || !sz[fmt]) { if (a->frames.empty()) a->error = "unknown ILDA format " + std::to_string(fmt); break; }
        if (n == 0) break;                                           // the end marker
        o += 32; n = std::min(n, (d.size() - o) / sz[fmt]);          // never read past the end of a cut-off file
        if (fmt == 2) { pal.clear(); for (size_t i = 0; i < n; i++) pal.push_back({d[o + i * 3] / 255.f, d[o + i * 3 + 1] / 255.f, d[o + i * 3 + 2] / 255.f}); if (pal.empty()) pal = defaultPalette(); o += n * 3; continue; }
        std::vector<Pt> pts(n); const bool z = fmt == 0 || fmt == 4;
        for (size_t i = 0; i < n; i++) {
            size_t q = o + i * sz[fmt]; Pt& p = pts[i]; p.v = {(int16_t)u16(q) / 32768.f, -(int16_t)u16(q + 2) / 32768.f}; q += z ? 6 : 4; p.blank = d[q] & 0x40;
            if (fmt >= 4) p.c = {d[q + 3] / 255.f, d[q + 2] / 255.f, d[q + 1] / 255.f}; else p.c = pal[std::min<size_t>(d[q + 1], pal.size() - 1)];
        }
        o += n * sz[fmt]; total += n; a->points = std::max(a->points, (int)n);
        Path raw; raw.raw = true; raw.p.reserve(n); raw.c.reserve(n); for (auto& p : pts) { raw.p.push_back(p.v); raw.c.push_back(p.blank ? Col() : p.c); }
        // remember a busy early frame for the pad picture
        if (a->frames.size() < 400) { int lit = 0; for (auto& p : pts) lit += !p.blank && p.c.peak() > .01f; if (lit > best) { best = lit; thumbPts = pts; } }
        Frame fr; if (n) fr.push_back(std::move(raw)); a->frames.push_back(std::move(fr));
        if (a->frames.size() >= 20000 || total > 8000000) break;
    }
    if (a->frames.empty() && a->error.empty()) a->error = "no frames inside";
    a->thumb = toFrame(thumbPts, .02f); if (a->thumb.size() > 80) a->thumb.resize(80);
    if (a->frames.size() > 1) { const size_t k = std::min<size_t>(48, a->frames.size()); for (size_t i = 0; i < k; i++) {
        std::vector<Pt> pts; for (auto& p : a->frames[i * a->frames.size() / k]) for (size_t q = 0; q < p.p.size(); q++) { Pt x; x.v = p.p[q]; x.c = p.c[q]; x.blank = p.c[q].peak() < .01f; pts.push_back(x); }
        Frame t = toFrame(pts, .03f); if (t.size() > 60) t.resize(60); a->film.push_back(std::move(t)); } }
    return a;
}
} // namespace deck
