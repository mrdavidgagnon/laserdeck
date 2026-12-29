#include "../src/Clips.h"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <random>
using namespace deck; int fails = 0;
#define CHECK(x) do { if (!(x)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static std::string hdr(int fmt, int n) { std::string s("ILDA\0\0\0", 7); s += (char)fmt; s += std::string(16, 'x'); s += (char)(n >> 8); s += (char)n; s += std::string(6, '\0'); return s; }
static void w16(std::string& s, int v) { s += (char)(v >> 8); s += (char)v; }
static std::shared_ptr<IldaAnim> run(const std::string& b) { { std::ofstream o("/tmp/t.ild", std::ios::binary); o << b; } return loadIlda("/tmp/t.ild", "t"); }
int main(int argc, char** argv) {
    CHECK(ilda::defaultPalette().size() == 64);
    { std::string s = hdr(5, 4); int P[4][2] = {{-16384, 16384}, {16384, 16384}, {16384, -16384}, {0, 0}}; for (int i = 0; i < 4; i++) { w16(s, P[i][0]); w16(s, P[i][1]); s += (char)(i == 0 || i == 3 ? 0x40 : 0); s += (char)10; s += (char)20; s += (char)250; } s += hdr(5, 0);
      auto a = run(s); CHECK(a->ok() && a->frames.size() == 1 && a->thumb.size() == 1 && a->frames[0][0].p.size() == 4 && a->frames[0][0].c[0].peak() == 0); auto& p = a->thumb[0]; CHECK(p.p.size() == 3 && std::fabs(p.p[0].x + .5f) < .01f && std::fabs(p.p[0].y + .5f) < .01f && std::fabs(p.p[2].y - .5f) < .01f); CHECK(p.c[0].r > .95f && p.c[0].b < .05f);
      for (size_t n = 0; n < s.size(); n++) run(s.substr(0, n)); }                                             // cut anywhere: no crash
    { std::string s = hdr(2, 2); s += std::string("\x00\x00\xff\xff\x00\x00", 6); s += hdr(1, 3); for (int i = 0; i < 3; i++) { w16(s, i * 1000); w16(s, 0); s += (char)0; s += (char)(i == 0 ? 0 : 200); } auto a = run(s); CHECK(a->ok() && a->frames[0][0].c.back().r == 1); }   // palette, index out of range
    { std::string s = hdr(0, 5); for (int i = 0; i < 5; i++) { w16(s, 5000); w16(s, 0); w16(s, 0); s += (char)0; s += (char)24; } auto a = run(s); CHECK(a->thumb.size() == 1 && a->thumb[0].dot() && a->thumb[0].c[0].g == 1); }   // a still beam
    CHECK(!run("hello, this is not a laser file at all")->ok()); CHECK(!run("")->ok());
    { std::mt19937 r(1); std::string s = hdr(4, 300); for (int i = 0; i < 3000; i++) s += (char)r(); s += hdr(4, 0); for (int k = 0; k < 3000; k++) { std::string t = s; for (int j = 0; j < 20; j++) t[r() % t.size()] = (char)r(); auto a = run(t); for (auto& f : a->frames) for (auto& p : f) for (auto& v : p.p) CHECK(std::isfinite(v.x) && std::fabs(v.x) <= 1 && std::fabs(v.y) <= 1); } }
    int ok = 0, bad = 0, frames = 0; double worst = 0; std::string slow;
    if (argc > 1) for (auto& e : std::filesystem::recursive_directory_iterator(argv[1])) { std::string x = e.path().extension().string(); for (auto& c : x) c = (char)tolower(c); if (x != ".ild") continue; auto t = std::chrono::steady_clock::now(); auto a = loadIlda(e.path().string(), "x"); double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); if (ms > worst) { worst = ms; slow = e.path().filename().string(); } if (a->ok()) { ok++; frames += (int)a->frames.size(); } else { bad++; printf("  not loaded: %s (%s)\n", e.path().filename().c_str(), a->error.c_str()); } }
    if (argc > 1) printf("real files: %d loaded, %d not, %d frames, slowest %.0f ms (%s)\n", ok, bad, frames, worst, slow.c_str());
    printf("%d failed\n", fails); return fails != 0;
}
