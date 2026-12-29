// Everything that knows about ofxLaser lives here. To use another output
// library, replace this file.
#pragma once
#include <map>
#include "ofxLaserManager.h"
#include "Guard.h"
#include "Show.h"
#include <atomic>
#include <thread>

namespace deck {

// Sits between ofxLaser and the real controller. Every frame, including test
// patterns, passes through here, so nothing can skip the safe / danger zones.
class GuardDac : public ofxLaser::DacBase {
public:
    std::shared_ptr<ofxLaser::DacBase> inner;
    std::function<void(std::vector<ofxLaser::Point>&)> process;
    std::atomic<bool> allowArm{false};

    explicit GuardDac(std::shared_ptr<ofxLaser::DacBase> d) : inner(std::move(d)) { colourShiftImplemented = inner->colourShiftImplemented; maxLatencyMS = 100; }
    bool sendFrame(const std::vector<ofxLaser::Point>& pts) override { std::vector<ofxLaser::Point> p = pts; process(p); return inner->sendFrame(p); }
    bool setPointsPerSecond(uint32_t v) override { return inner->setPointsPerSecond(v); }
    uint32_t getPointsPerSecond() override { return inner->getPointsPerSecond(); }
    bool setColourShift(float v) override { return inner->setColourShift(v); }
    string getType() override { return inner->getType(); }
    string getRawId() override { return inner->getRawId(); }
    int getStatus() override { return inner->getStatus(); }
    string getStatusSummary() override { return inner->getStatusSummary(); }
    void reset() override { inner->reset(); }
    void close() override { inner->close(); }
    void setArmed(bool a) override { armed = a && allowArm; inner->setArmed(armed); }
    bool isReadyForFrame(int ms) override { return inner->isReadyForFrame(ms); }
};

// Points that go out exactly as given, with no respacing or reordering.
class RawShape : public ofxLaser::Shape {
public:
    RawShape(const std::vector<glm::vec3>& p, const std::vector<ofFloatColor>& c) { points = p; colours = c; reversable = false; profileLabel = OFXLASER_PROFILE_FAST; }
    std::shared_ptr<ofxLaser::Shape> clone() const override { return std::make_shared<RawShape>(points, colours); }
    void appendPointsToVector(std::vector<ofxLaser::Point>& d, const ofxLaser::RenderProfile&, float) override { for (size_t i = 0; i < points.size(); i++) d.push_back(ofxLaser::Point(points[i], colours[i])); }
    void addPreviewToMesh(ofMesh& m) override { for (size_t i = 0; i < points.size(); i++) { m.addVertex(points[i]); m.addColor(colours[i]); } }
    bool clipNearPlane(float) override { return false; }
    bool clipToRectangle() override { return false; }
};

struct LaserCfg {
    ZoneGuard guard;
    bool confirmed = false;        // zones checked by a person, for this controller
    std::string confirmedDac;
    float power = .25f;            // ceiling, on top of the master
    bool inService = true;         // false = marked offline by hand: never arms, and clips close up the gap
    int rated = 50;                // what the galvos are rated for, in thousands of points a second
    // Where the projector really is, for the preview only. Metres and degrees.
    float px = 0, py = 1.3f, pz = 0, aim = 0, tilt = 9, scan = 48; bool hung = false, swap = false;
};
enum Pattern { PT_CIRCLE, PT_CORNERS, PT_GRID, PT_COLOUR, PT_BLANK, PT_DOTS, PT_SPEED, PT_BORDER, PT_COUNT };
inline const char* patternName(int i) { static const char* n[] = {"Circle + square", "Corners", "Grid", "Colour lines", "Blanking", "Dots", "Speed steps", "Zone border"}; return n[i]; }
inline const char* patternHelp(int i) { static const char* n[] = {
    "The circle should be round and just touch the square on all four sides.", "Corners should be sharp. Rounded = too fast. Little loops or hooks = overshoot.",
    "Lines should be straight and evenly spaced, and meet cleanly at the edges.", "Each line should start and end exactly under the one above, in one colour. If not, change Colour delay.",
    "Dashes should line up in every row. If rows look combed, change Colour delay.", "Dots should be small and round, with no tails between them.",
    "Zigzags get faster to the right. The first one that shrinks is where the galvos give up.", "The edge of the selected zone."}; return n[i]; }

class Output : public ofxLaser::Manager {
public:
    LaserCfg cfg[LASERS];
    bool wantArmed[LASERS] = {};
    std::vector<GPoint> live[LASERS];   // exactly what goes to the controller
    int blanked[LASERS] = {};
    bool lineup = false; float lineupLevel = .12f;
    int pattern = -1, patternLaser = 0; float patternSize = .5f, patternLevel = .12f;     // tuning picture, on one laser at a time
    int selLaser = 0, selZone = -1;
    std::string notice; float noticeAt = -100;

    void setup() {
        setGuiVisible(false);
        setCanvasSize(LASERS * STRIDE - 200, 800);
        bool ok = getNumLasers() == LASERS && getNumZones() >= LASERS;
        for (int i = 0; ok && i < LASERS; i++) ok = getLaser(i)->outputZones.size() == 1 && getLaser(i)->hasZone(canvasTarget->getInputZoneForZoneIndex(i)->getZoneId());
        if (!ok) {
            building = true;
            while (getNumLasers() > 0) { auto l = getLaser(0); deleteLaser(l); }
            while (getNumZones() > 0) { auto z = canvasTarget->getInputZoneForZoneIndex(0); deleteZone(z); }
            for (int i = 0; i < LASERS; i++) {
                createAndAddLaser(); ofxLaser::ZoneId z = addZone(i * STRIDE, 0, 800, 800); addZoneToLaser(z, i);
                
            }
            building = false; saveSettings();
        }
        // Pictures are placed by the projection zones, so ofxLaser itself must not move anything.
        for (int i = 0; i < LASERS; i++) neutral(i);
        for (int i = 0; i < LASERS; i++) if (cfg[i].guard.zones.empty()) { cfg[i].guard.zones = {{false, 100, 100, 600, 600}}; cfg[i].confirmed = false; }
        lastBeat = nowMs(); alive = true;
        // If the app stops producing frames for a second, everything disarms.
        watchdog = std::thread([this] {
            while (alive) { std::this_thread::sleep_for(std::chrono::milliseconds(50));
                if (nowMs() - lastBeat > 1000) { std::lock_guard<std::mutex> l(guardMutex); for (auto& g : guards) if (g) { g->allowArm = false; g->inner->setArmed(false); } tripped = true; } }
        });
    }
    void shutdown() { disarmAll(); alive = false; if (watchdog.joinable()) watchdog.join(); saveSettings(); }
    ~Output() { alive = false; if (watchdog.joinable()) watchdog.join(); }

    // ofxLaser's own panels can add or delete lasers. This app has exactly four.
    void createAndAddLaser() override { if (building) Manager::createAndAddLaser(); else say("LaserDeck runs exactly four lasers"); }
    bool deleteLaser(std::shared_ptr<ofxLaser::Laser>& l) override { if (building) return Manager::deleteLaser(l); say("LaserDeck runs exactly four lasers"); return false; }
    bool deleteZone(std::shared_ptr<ofxLaser::InputZone> z) override { return building && Manager::deleteZone(z); }

    void say(const std::string& s) { notice = s; noticeAt = ofGetElapsedTimef(); }

    bool dacGood(int i) { auto l = getLaser(i); return l->hasDac() && l->getDac()->getStatus() != OFXLASER_DACSTATUS_ERROR; }
    bool zonesOk(int i) { return cfg[i].confirmed && cfg[i].confirmedDac == getLaser(i)->dacLabel.get(); }
    std::string whyNot(int i) {
        if (!cfg[i].inService) return "marked offline";
        if (!getLaser(i)->hasDac()) return "no controller assigned";
        if (!dacGood(i)) return "controller not responding";
        if (!lineup && !zonesOk(i)) return "zones not confirmed";
        return "";
    }
    bool arm(int i) {
        std::string w = whyNot(i);
        if (!w.empty()) { say("Laser " + ofToString(i + 1) + " not armed: " + w); return false; }
        wantArmed[i] = true; applyArm(i); notice.clear(); return true;
    }
    void disarm(int i) { wantArmed[i] = false; applyArm(i); }
    void armAll() { std::string msg; int n = 0; for (int i = 0; i < LASERS; i++) { if (!cfg[i].inService) continue; if (arm(i)) n++; else msg += (msg.empty() ? "" : ", ") + ofToString(i + 1) + ": " + whyNot(i); } if (!msg.empty()) say("Armed " + ofToString(n) + " of 4. Not armed: " + msg); }
    void disarmAll() { for (int i = 0; i < LASERS; i++) disarm(i); }
    bool anyArmed() const { for (bool b : wantArmed) if (b) return true; return false; }
    void setLineup(bool on) { lineup = on; if (!on) for (int i = 0; i < LASERS; i++) if (wantArmed[i] && !zonesOk(i)) { disarm(i); say("Laser " + ofToString(i + 1) + " disarmed: zones not confirmed"); } }

    void zonesChanged(int i) { cfg[i].confirmed = false; if (!lineup && wantArmed[i]) { disarm(i); say("Laser " + ofToString(i + 1) + " disarmed: zones changed"); } }
    void confirmZones(int i) { if (!getLaser(i)->hasDac()) { say("Assign a controller to laser " + ofToString(i + 1) + " first"); return; } cfg[i].confirmed = true; cfg[i].confirmedDac = getLaser(i)->dacLabel.get(); }

    void nextDac(int i) {     // cycles: unassigned controllers, then none
        disarm(i); auto l = getLaser(i); auto list = dacAssigner.getAvailableDacList(); const std::string cur = l->hasDac() ? l->dacLabel.get() : "";
        size_t at = 0; for (size_t k = 0; k < list.size(); k++) if (!cur.empty() && list[k]->getLabel() == cur) at = k + 1;
        for (size_t k = at; k < list.size(); k++) if (!list[k]->assignedLaser) { std::string n = list[k]->getLabel(); dacAssigner.assignToLaser(n, l); saveSettings(); return; }
        if (!cur.empty()) { dacAssigner.disconnectDacFromLaser(l); saveSettings(); } else say(list.empty() ? "No Ether Dream found on this network yet" : "Every controller found is already assigned");
    }
    void autoAssign() { auto list = dacAssigner.getAvailableDacList(); int n = 0; for (int i = 0; i < LASERS; i++) { auto l = getLaser(i); if (l->hasDac()) continue; for (auto& d : list) if (!d->assignedLaser) { std::string s = d->getLabel(); if (dacAssigner.assignToLaser(s, l)) n++; break; } } saveSettings(); say(n ? "Assigned " + ofToString(n) + ". Use LINE-UP to check which is which" : list.empty() ? "No Ether Dream found on this network yet" : "Nothing left to assign"); }
    struct Dac { std::string label, name, address; int laser; bool online, busy; };
    std::vector<Dac> dacs() { std::vector<Dac> v; for (auto& d : dacAssigner.getAvailableDacList()) { int L = -1; for (int i = 0; i < LASERS; i++) if (d->assignedLaser == getLaser(i)) L = i; v.push_back({d->getLabel(), dacAssigner.getDisplayLabelForLabel(d->getLabel()), d->address, L, d->available, d->unavailable}); }
        for (int i = 0; i < LASERS; i++) { auto l = getLaser(i); const std::string n = l->dacLabel.get(); if (n.empty()) continue; bool have = false; for (auto& d : v) have |= d.label == n; if (!have) v.push_back({n, n, "", i, false, false}); }      // remembered, but not on the network now
        return v; }
    std::map<std::string, float> released;
    bool justReleased(const std::string& l) const { auto f = released.find(l); return f != released.end() && ofGetElapsedTimef() - f->second < 6; }
    void unassign(int k) { auto l = getLaser(k); if (!l->hasDac()) return; disarm(k); released[l->dacLabel.get()] = ofGetElapsedTimef(); dacAssigner.disconnectDacFromLaser(l); }
    // Give a controller to laser i (-1 = nobody). If that laser already has one, the two swap places.
    void assign(const std::string& label, int i) {
        int from = -1; for (int k = 0; k < LASERS; k++) { auto l = getLaser(k); if (l->hasDac() && l->dacLabel.get() == label) from = k; } if (from == i) return;
        std::string other; if (i >= 0 && getLaser(i)->hasDac()) other = getLaser(i)->dacLabel.get();
        if (from >= 0) unassign(from); if (i >= 0) unassign(i);
        if (i >= 0) { disarm(i); if (!dacAssigner.assignToLaser(label, getLaser(i))) say("Could not connect to " + label); else if (from >= 0 && !other.empty()) { if (dacAssigner.assignToLaser(other, getLaser(from))) say("Lasers " + ofToString(from + 1) + " and " + ofToString(i + 1) + " swapped. Confirm their zones again"); else say("Could not connect to " + other); } }
        saveSettings();
    }
    void setService(int i, bool on) { cfg[i].inService = on; if (!on) { disarm(i); say("Laser " + ofToString(i + 1) + " marked offline"); } }
    void neutralAll() { for (int i = 0; i < LASERS; i++) neutral(i); }
    void setKpps(int i, int k) { getLaser(i)->pps = ofClamp(k, 12, 60) * 1000; }
    int kpps(int i) { return (int)std::lround(getLaser(i)->pps / 1000.f); }

    // Every projection zone in the order clips see them: laser 1 to 4, and left to right within a laser.
    std::vector<ZoneRef> zoneList(bool all = false) const {
        std::vector<ZoneRef> v;
        for (int L = 0; L < LASERS; L++) { if (!all && !cfg[L].inService) continue; std::vector<ZoneRef> m; int n = 0; auto& zs = cfg[L].guard.zones; for (size_t z = 0; z < zs.size() && n < 4; z++) if (!zs[z].danger) { m.push_back({L, L * 4 + n, (int)z}); n++; }
            std::stable_sort(m.begin(), m.end(), [&](const ZoneRef& a, const ZoneRef& b) { return zs[a.zone].x + zs[a.zone].w / 2 < zs[b.zone].x + zs[b.zone].w / 2; }); v.insert(v.end(), m.begin(), m.end()); }
        return v;
    }
    int zoneCount(int L) const { int n = 0; for (auto& z : cfg[L].guard.zones) n += !z.danger; return n; }
    static std::string zoneName(const ZoneRef& z) { return ofToString(z.laser + 1) + std::string(1, (char)('A' + z.bit % 4)); }

    std::string dacName(int i) { auto l = getLaser(i); return l->hasDac() ? dacAssigner.getDisplayLabelForLabel(l->dacLabel.get()) : "no controller"; }

    void frame(Show& show) {
        show.zones = zoneList();
        if (tripped.exchange(false)) { disarmAll(); say("Disarmed: the app froze for over a second"); }
        lastBeat = nowMs();
        if (std::fabs(globalBrightness - show.master) > 1e-4f) globalBrightness = show.master;
        for (int i = 0; i < LASERS; i++) {
            auto l = getLaser(i); wrap(i);
            if (std::fabs(l->intensity - cfg[i].power) > 1e-4f) l->intensity = cfg[i].power;
            if (wantArmed[i] && !whyNot(i).empty()) { say("Laser " + ofToString(i + 1) + " disarmed: " + whyNot(i)); disarm(i); }
            applyArm(i);
            blackoutNow = show.blackout;
            const int k = kpps(i); if (l->pps != ofClamp(k, 12, 60) * 1000) l->pps = ofClamp(k, 12, 60) * 1000;
        }
        if (!lineup) for (auto& z : show.zones) if (!(pattern >= 0 && z.laser == patternLaser)) for (auto& p : show.render(z)) draw(z, p);
        send();
        for (int i = 0; i < LASERS; i++) if (!getLaser(i)->hasDac()) { auto pts = getLaser(i)->getLaserPoints(); process(i, pts); }
    }

private:
    static constexpr int STRIDE = 1000;
    std::shared_ptr<GuardDac> guards[LASERS]; std::mutex guardMutex; std::thread watchdog;
    std::atomic<bool> alive{false}, tripped{false}; std::atomic<int64_t> lastBeat{0}; bool blackoutNow = false, building = false;
    static int64_t nowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

    void neutral(int i) { auto l = getLaser(i); l->flipX = false; l->flipY = false; l->rotation = 0; l->mountOrientation = 0; if (!l->outputZones.empty()) l->outputZones[0]->zoneTransformQuad.setDst(ofRectangle(0, 0, 800, 800)); }
    void applyArm(int i) { auto l = getLaser(i); if (guards[i]) guards[i]->allowArm = wantArmed[i]; if (l->armed != wantArmed[i]) l->armed = wantArmed[i]; }

    // Makes sure this laser's controller is behind this laser's own guard.
    void wrap(int i) {
        auto l = getLaser(i);
        if (!l->hasDac()) { if (guards[i]) { std::lock_guard<std::mutex> k(guardMutex); guards[i] = nullptr; wantArmed[i] = false; } return; }
        auto d = l->getDac();
        if (guards[i] && d.get() == guards[i].get()) return;
        while (auto g = std::dynamic_pointer_cast<GuardDac>(d)) d = g->inner;
        auto g = std::make_shared<GuardDac>(d);
        g->process = [this, i](std::vector<ofxLaser::Point>& p) { process(i, p); };
        { std::lock_guard<std::mutex> k(guardMutex); guards[i] = g; }
        wantArmed[i] = false; l->setDac(g);     // a new or reconnected controller always starts disarmed
    }

    void process(int i, std::vector<ofxLaser::Point>& pts) {
        std::vector<GPoint>& v = live[i]; v.clear();
        if (lineup) outlines(i, v); else if (pattern >= 0 && patternLaser == i) tuning(i, v); else for (auto& p : pts) v.push_back({p.x, p.y, p.r, p.g, p.b});
        auto l = getLaser(i);
        const int lag = (int)std::ceil(l->pps / 10000.f * l->scannerSync) + 1;
        blanked[i] = cfg[i].guard.apply(v, lag);
        if (blackoutNow) for (auto& p : v) p.r = p.g = p.b = 0;
        pts.resize(v.size());
        for (size_t k = 0; k < v.size(); k++) { pts[k].x = v[k].x; pts[k].y = v[k].y; pts[k].r = v[k].r; pts[k].g = v[k].g; pts[k].b = v[k].b; }
    }

    // Line-up: the real rectangles, drawn just on the permitted side of each edge.
    void outlines(int i, std::vector<GPoint>& v) {
        float x = 400, y = 400; const float hi = 255 * lineupLevel; auto& zs = cfg[i].guard.zones; const float m = cfg[i].guard.margin + 3;
        auto go = [&](float tx, float ty, float step, float r, float g) { float d = std::hypot(tx - x, ty - y); int n = std::max(1, (int)std::ceil(d / step)); float sx = x, sy = y; for (int k = 1; k <= n; k++) v.push_back({sx + (tx - sx) * k / n, sy + (ty - sy) * k / n, r, g, 0}); x = tx; y = ty; };
        for (size_t z = 0; z < zs.size(); z++) {
            const Zone& q = zs[z]; const bool blink = i == selLaser && (int)z == selZone && fmodf(ofGetElapsedTimef(), .5f) < .2f; const float r = q.danger && !blink ? hi : 0, g = q.danger || blink ? 0 : hi, o = q.danger ? m : -m;
            const float a = ofClamp(q.x - o, 2, 798), b = ofClamp(q.y - o, 2, 798), c = ofClamp(q.x + q.w + o, 2, 798), d = ofClamp(q.y + q.h + o, 2, 798);
            const float cx[] = {a, c, c, a, a}, cy[] = {b, b, d, d, b};
            go(a, b, 14, 0, 0); for (int k = 0; k < 6; k++) v.push_back({x, y, 0, 0, 0});
            for (int e = 1; e < 5; e++) { go(cx[e], cy[e], 9, r, g); for (int k = 0; k < 4; k++) v.push_back({x, y, r, g, 0}); }
            for (int k = 0; k < 4; k++) v.push_back({x, y, 0, 0, 0});
        }
        // the laser's number, in white, so you can see which projector is which
        for (auto& q : zs) if (!q.danger) {
            const float h = std::min(q.w, q.h) * .16f, w = h * .55f, cx = q.x + q.w / 2, cy = q.y + q.h / 2; static const std::vector<std::vector<V2>> digit = {{{0, -1}, {0, 1}}, {{-1, -1}, {1, -1}, {1, 0}, {-1, 0}, {-1, 1}, {1, 1}}, {{-1, -1}, {1, -1}, {0, 0}, {1, 0}, {1, 1}, {-1, 1}}, {{.5f, 1}, {.5f, -1}, {-1, .3f}, {1, .3f}}};
            bool first = true; for (auto& p : digit[i]) { const float X = cx + p.x * w, Y = cy + p.y * h; if (first) { go(X, Y, 14, 0, 0); for (int k = 0; k < 6; k++) v.push_back({x, y, 0, 0, 0}); } else { const size_t at = v.size(); go(X, Y, 7, hi, hi); for (int k = 0; k < 4; k++) v.push_back({x, y, hi, hi, 0}); for (size_t k = at; k < v.size(); k++) v[k].b = hi; } first = false; }
            for (int k = 0; k < 4; k++) v.push_back({x, y, 0, 0, 0}); break;
        }
        go(400, 400, 14, 0, 0);
    }

    // Tuning pictures. The points are fixed, so only the speed setting changes how hard the galvos work.
    void tuning(int i, std::vector<GPoint>& v) {
        const Zone* q = nullptr; auto& zs = cfg[i].guard.zones; if (selLaser == i && selZone >= 0 && selZone < (int)zs.size() && !zs[selZone].danger) q = &zs[selZone]; for (auto& z : zs) if (!q && !z.danger) q = &z; if (!q) { v.push_back({400, 400, 0, 0, 0}); return; }
        const float cx = q->x + q->w / 2, cy = q->y + q->h / 2, room = std::min(q->w, q->h) / 2 - cfg[i].guard.margin - 2, R = std::max(10.f, room * patternSize), hi = 255 * patternLevel; float x = cx, y = cy; const Col W{1, 1, 1};
        auto put = [&](float X, float Y, Col c) { x = X; y = Y; v.push_back({X, Y, c.r * hi, c.g * hi, c.b * hi}); };
        auto hold = [&](int n, Col c) { for (int k = 0; k < n; k++) put(x, y, c); };
        auto line = [&](float X, float Y, int n, Col c) { const float sx = x, sy = y; for (int k = 1; k <= n; k++) put(sx + (X - sx) * k / n, sy + (Y - sy) * k / n, c); };
        auto jump = [&](float X, float Y) { hold(3, Col()); line(X, Y, 8 + (int)(std::hypot(X - x, Y - y) / 24), Col()); hold(6, Col()); };
        auto ring = [&](float r, int n, Col c) { for (int k = 0; k <= n + 2; k++) put(cx + r * std::sin(k * PI2 / n), cy - r * std::cos(k * PI2 / n), c); };
        switch (pattern) {
        case PT_CIRCLE: jump(cx - R, cy - R); for (auto& p : {V2{R, -R}, V2{R, R}, V2{-R, R}, V2{-R, -R}}) { line(cx + p.x, cy + p.y, 24, W); hold(3, W); } jump(cx, cy - R); ring(R, 72, {0, 1, 0}); jump(cx - R * .3f, cy); line(cx + R * .3f, cy, 10, {1, 0, 0}); jump(cx, cy - R * .3f); line(cx, cy + R * .3f, 10, {1, 0, 0}); break;
        case PT_CORNERS: jump(cx - R, cy - R); for (int e = 0; e < 2; e++) for (auto& p : {V2{R, -R}, V2{R, R}, V2{-R, R}, V2{-R, -R}}) { const float s = e ? .5f : 1; if (e && p.x == R && p.y == -R) jump(cx - R * s, cy - R * s); line(cx + p.x * s, cy + p.y * s, 16, W); } break;      // no pause at the corners, on purpose
        case PT_GRID: for (int k = 0; k < 5; k++) { const float o = -R + R * k / 2, d = k % 2 ? 1 : -1; jump(cx + R * d, cy + o); line(cx - R * d, cy + o, 24, {0, 1, 0}); hold(2, {0, 1, 0}); } for (int k = 0; k < 5; k++) { const float o = R - R * k / 2, d = k % 2 ? 1 : -1; jump(cx + o, cy + R * d); line(cx + o, cy - R * d, 24, {0, 1, 0}); hold(2, {0, 1, 0}); } break;
        case PT_COLOUR: { const Col c[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 0}, {0, 1, 1}, {1, 0, 1}, {1, 1, 1}}; for (int k = 0; k < 7; k++) { const float o = -R + 2 * R * k / 6, d = k % 2 ? 1 : -1; jump(cx + R * d, cy + o); line(cx - R * d, cy + o, 26, c[k]); } break; }
        case PT_BLANK: for (int k = 0; k < 6; k++) { const float o = -R + 2 * R * k / 5, d = k % 2 ? 1 : -1; jump(cx + R * d, cy + o); for (int g = 0; g < 9; g++) line(cx + R * d * (1 - 2 * (g + 1) / 9.f), cy + o, 5, g % 2 ? Col() : W); } break;
        case PT_DOTS: for (int k = 0; k < 9; k++) { const int r = k / 3, c = r % 2 ? 2 - k % 3 : k % 3; jump(cx - R + R * c, cy - R + R * r); hold(10, W); } break;
        case PT_SPEED: { jump(cx - R, cy + R * .6f); float X = -1; for (int g = 0; g < 7; g++) { const int n = std::max(1, (int)std::lround(20 / std::pow(1.6f, g))); for (int k = 0; k < 2; k++) { X += 1 / 7.f; line(cx + R * X, cy + (k ? 1 : -1) * R * .6f, n, g % 2 ? Col{0, 1, 1} : Col{0, 1, 0}); } } break; }
        case PT_BORDER: { const float w = q->w / 2 - cfg[i].guard.margin - 2, h = q->h / 2 - cfg[i].guard.margin - 2; jump(cx - w, cy - h); for (auto& p : {V2{w, -h}, V2{w, h}, V2{-w, h}, V2{-w, -h}}) { line(cx + p.x, cy + p.y, 60, W); hold(4, W); } break; }
        }
        jump(cx, cy);
    }

    // Puts a picture inside one projection zone, just clear of its edges.
    void draw(const ZoneRef& ref, const Path& p) {
        const int i = ref.laser; const Zone z = cfg[i].guard.zones[ref.zone]; const float m = cfg[i].guard.margin + 1, hw = std::max(1.f, z.w / 2 - m), hh = std::max(1.f, z.h / 2 - m), ox = i * STRIDE + z.x + z.w / 2, oy = z.y + z.h / 2;
        auto X = [&](V2 v) { for (int t = 0; t < z.turn; t++) v = {-v.y, v.x}; if (z.flipX) v.x = -v.x; if (z.flipY) v.y = -v.y; return glm::vec3(ox + v.x * hw, oy + v.y * hh, 0); };
        auto C = [](Col c) { return ofColor(ofClamp(c.r, 0, 1) * 255, ofClamp(c.g, 0, 1) * 255, ofClamp(c.b, 0, 1) * 255); };
        if (p.raw) {
            std::vector<glm::vec3> q; std::vector<ofFloatColor> col; q.reserve(p.p.size() + 64); col.reserve(p.p.size() + 64);
            for (size_t k = 0; k < p.p.size(); k++) {
                V2 v = p.p[k]; Col c = p.c[k]; if (!(std::fabs(v.x) <= 1 && std::fabs(v.y) <= 1)) { v = {clampf(v.x, -1, 1), clampf(v.y, -1, 1)}; c = Col(); }      // off the edge: dark
                const glm::vec3 to = X(v); const ofFloatColor o(ofClamp(c.r, 0, 1), ofClamp(c.g, 0, 1), ofClamp(c.b, 0, 1));
                if (!q.empty()) { const glm::vec3 from = q.back(); const int n = (int)std::ceil(glm::length(to - from) / (c.peak() > 0 ? 32.f : 54.f)); for (int s = 1; s < n; s++) { q.push_back(from + (to - from) * ((float)s / n)); col.push_back(o); } }   // no step too long for the mirrors
                q.push_back(to); col.push_back(o);
            }
            if (q.size() > 1) canvasTarget->addShape(std::make_shared<RawShape>(q, col), false, ofRectangle());
            return;
        }
        if (p.dot()) { V2 v = p.p[0]; if (std::fabs(v.x) <= 1 && std::fabs(v.y) <= 1 && p.c[0].peak() > .004f) drawDot(X(v), C(p.c[0])); return; }
        std::vector<glm::vec3> pts; std::vector<ofColor> cols; float turn = 1, top = 0;
        auto flush = [&] { if (pts.size() > 1 && top > .004f) drawPolyFromPoints(pts, cols, false, turn < .85f ? OFXLASER_PROFILE_DEFAULT : OFXLASER_PROFILE_FAST); pts.clear(); cols.clear(); turn = 1; top = 0; };
        for (size_t k = 1; k < p.p.size(); k++) {     // clip to the frame, so one laser's picture can never reach another's
            V2 a = p.p[k - 1], b = p.p[k]; float t0 = 0, t1 = 1, d[2] = {b.x - a.x, b.y - a.y}, o[2] = {a.x, a.y}; bool in = true;
            for (int q = 0; q < 2 && in; q++) { if (std::fabs(d[q]) < 1e-7f) { in = std::fabs(o[q]) <= 1; continue; } float u = (-1 - o[q]) / d[q], w = (1 - o[q]) / d[q]; if (u > w) std::swap(u, w); t0 = std::max(t0, u); t1 = std::min(t1, w); in = t0 <= t1; }
            if (!in) { flush(); continue; }
            if (t0 > 0) flush();
            if (pts.empty()) { pts.push_back(X({a.x + d[0] * t0, a.y + d[1] * t0})); cols.push_back(C(mix(p.c[k - 1], p.c[k], t0))); }
            if (pts.size() > 1) { glm::vec3 u = pts.back() - pts[pts.size() - 2], w = X({a.x + d[0] * t1, a.y + d[1] * t1}) - pts.back(); float lu = glm::length(u), lw = glm::length(w); if (lu > .01f && lw > .01f) turn = std::min(turn, glm::dot(u, w) / (lu * lw)); }
            pts.push_back(X({a.x + d[0] * t1, a.y + d[1] * t1})); cols.push_back(C(mix(p.c[k - 1], p.c[k], t1))); top = std::max(top, std::max(p.c[k - 1].peak(), p.c[k].peak()));
            if (t1 < 1) flush();
        }
        flush();
    }
};
} // namespace deck
