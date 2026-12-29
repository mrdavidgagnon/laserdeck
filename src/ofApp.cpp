#include "ofApp.h"
using namespace deck;

namespace {
const ofColor BG(14, 15, 18), PANEL(24, 26, 31), LINE(48, 52, 61), TXT(226, 229, 235), DIM(145, 152, 166), GREEN(62, 207, 112), RED(240, 72, 72), AMBER(245, 178, 50), BLUE(92, 156, 255), PAD(36, 39, 47);
ofColor toOf(Col c, float k = 1) { return ofColor(ofClamp(c.r * k, 0, 1) * 255, ofClamp(c.g * k, 0, 1) * 255, ofClamp(c.b * k, 0, 1) * 255); }
const char* PADKEYS = "12345678qwertyuiasdfghjkzxcvbnm,";      // first four rows
const ofRectangle VIEW(806, 66, 784, 330), SIDE(806, 442, 784, 450);
}

void ofApp::setup() {
    ofSetFrameRate(60); ofSetVerticalSync(true); ofSetEscapeQuitsApp(false); ofBackground(BG); ofSetCircleResolution(32); ofSetLogLevel(OF_LOG_ERROR);
    if (startFullscreen) ofSetFullscreen(true);
    else { const float w = std::min({1600.f, ofGetScreenWidth() * .96f, ofGetScreenHeight() * .86f * 16 / 9}); if (w > 600 && w < 1590) { ofSetWindowShape(w, w * 9 / 16); ofSetWindowPosition((ofGetScreenWidth() - w) / 2, 40); } }
    lib.start(ofToDataPath("ilda", true)); load(); out.setup();
    apc.send = [this](const Apc40::Msg& m) { midi.send(m); };
    apc.onStop = [this] { out.disarmAll(); out.say("Disarmed"); }; apc.onArm = [this] { out.armAll(); };
    apc.onLineup = [this] { out.setLineup(!out.lineup); }; apc.isArmed = [this] { return out.anyArmed(); }; apc.isLineup = [this] { return out.lineup; };
    midi.onConnect = [this] { apc.connect(); }; midi.onDisconnect = [this] { apc.disconnect(); out.say("APC40 unplugged. Lasers still running: tap ARMED to disarm"); };
    touchIn.on = [this](TouchInput::What w, int id, float x, float y) { x *= ofGetWidth(); y *= ofGetHeight(); if (w == TouchInput::DOWN) pDown(id, x, y); else if (w == TouchInput::MOVE) pMove(id, x, y); else pUp(id); };
    if (!scriptPath.empty()) { ofBuffer buf = ofBufferFromFile(scriptPath, false); for (auto& l : buf.getLines()) { size_t p = l.find(' '); if (p != std::string::npos && l[0] != '#') script.push_back({ofToDouble(l.substr(0, p)), l.substr(p + 1)}); } }
    lastT = ofGetElapsedTimef(); lastSig = stateSig();
}

// Test driver, used by tests/: "<seconds> <command> ..."
void ofApp::runScript() {
    if (clickPending && --clickPending == 0) pUp(-1);
    while (scriptAt < script.size() && ofGetElapsedTimef() >= script[scriptAt].t) {
        std::stringstream ss(script[scriptAt++].cmd); std::string c; ss >> c;
        if (c == "midi") { Apc40::Msg m; int b; while (ss >> std::hex >> b) m.push_back((unsigned char)b); apc.receive(m); }
        else if (c == "shot") { std::string f; ss >> f; ofPixels px; ui.readToPixels(px); ofSaveImage(px, f); }
        else if (c == "assign") out.autoAssign();
        else if (c == "confirm") for (int i = 0; i < LASERS; i++) out.confirmZones(i);
        else if (c == "zone") { int L, d; Zone z; ss >> L >> d >> z.x >> z.y >> z.w >> z.h; z.danger = d; if (d == 0) out.cfg[L].guard.zones.clear(); if (d == 2) z.danger = false; out.cfg[L].guard.zones.push_back(z); out.zonesChanged(L); out.selLaser = L; out.selZone = (int)out.cfg[L].guard.zones.size() - 1; }
        else if (c == "tab") ss >> tab;
        else if (c == "big") { int p = -1; ss >> p; big = p >= 0; if (big) bigPage = p; }
        else if (c == "pattern") { ss >> out.pattern; }
        else if (c == "place") { int L; ss >> L; auto& k = out.cfg[L]; ss >> k.px >> k.py >> k.pz >> k.aim >> k.tilt; }
        else if (c == "kpps") { int L, k; ss >> L >> k; out.setKpps(L, k); }
        else if (c == "span") { int i, v; ss >> i >> v; show.clips[i].span = v; }
        else if (c == "sel") { ss >> out.selLaser >> out.selZone; }
        else if (c == "fog") ss >> fog.density >> fog.irregular;
        else if (c == "fx") { ss >> editFx; }
        else if (c == "service") { int L, v; ss >> L >> v; out.setService(L, v); }
        else if (c == "key") { int k; ss >> k; keyPressed(k); keyReleased(k); }
        else if (c == "click") { float x, y; ss >> x >> y; pDown(-1, x * S, y * S); clickPending = 8; }
        else if (c == "import") { std::string p; std::getline(ss >> std::ws, p); lib.import({p}); assignTo[ofFilePath::getFileName(p)] = nextFree(0); }
        else if (c == "freeze") { int ms; ss >> ms; ofSleepMillis(ms); }
        else if (c == "stat") { std::cerr << "STAT master " << show.master << " fx"; for (float f : show.fx) std::cerr << " " << f; std::cerr << " points " << out.live[0].size() << " loops " << frames << " maxgap " << maxGap << " clips"; for (size_t i = 0; i < show.clips.size(); i++) if (show.playing((int)i)) std::cerr << " " << show.clips[i].name; std::cerr << " zone0"; for (auto& z : out.cfg[0].guard.zones) std::cerr << " [" << z.x << "," << z.y << "," << z.w << "," << z.h << "]"; std::cerr << std::endl; frames = 0; maxGap = 0; }
        else if (c == "noui") ss >> noUi;                        // skip drawing, for slow emulators
        else if (c == "quit") ofExit();
    }
}

int ofApp::nextFree(int from) const { for (int k = 0; k < (int)show.clips.size(); k++) { int i = (from + k) % (int)show.clips.size(); bool taken = show.clips[i].used; for (auto& a : assignTo) taken |= a.second == i; if (!taken) return i; } return -1; }
void ofApp::addFile(const Library::Item& it, int pad) { if (pad < 0) { out.say("Every pad is in use"); return; } assignTo[it.label] = pad; lib.import({it.path}); }

void ofApp::update() {
    out.update();
    double t = ofGetElapsedTimef(); apc.now = t; maxGap = std::max(maxGap, t - lastT); frames++;
    touchIn.update(t, ofGetWindowMode() == OF_FULLSCREEN || getenv("LASERDECK_TOUCH_TEST"));
    midi.update([this](const std::vector<unsigned char>& m) { apc.receive(m); });
    runScript();
    for (auto& c : show.clips) if (c.ilda() && !c.anim) c.anim = lib.get(c.file);
    for (auto& r : lib.poll()) {
        // a copy may have been renamed to avoid overwriting; match on the original name first
        auto a = assignTo.find(r.file); if (a == assignTo.end()) for (auto i = assignTo.begin(); i != assignTo.end(); ++i) if (r.file.rfind(ofFilePath::removeExt(i->first), 0) == 0) { a = i; break; }
        const int pad = a == assignTo.end() ? nextFree(0) : a->second; if (a != assignTo.end()) assignTo.erase(a);
        if (!r.error.empty()) { failed++; lastFail = r.file + ": " + r.error; } else if (pad >= 0) { show.pads[pad] = PadState(); show.clips[pad] = ildaClip(r.file); show.clips[pad].anim = lib.get(r.file); imported++; touch(); }
        if (!lib.busy()) { out.say((imported ? "Added " + ofToString(imported) + (imported == 1 ? " clip" : " clips") : "") + (failed ? (imported ? ". " : "") + (failed == 1 ? lastFail : ofToString(failed) + " files could not be added") : "")); imported = failed = 0; assignTo.clear(); lib.rescan(); }
    }
    show.update(t - lastT); lastT = t;
    out.frame(show); apc.refresh();
    if (frames % 15 == 0) { std::string sig = stateSig(); if (sig != lastSig) { lastSig = sig; touch(); } }
    if (dirty && t - dirtyAt > 1) { save(); dirty = false; }
}
void ofApp::exit() { out.shutdown(); if (dirty) save(); midi.close(); touchIn.close(); lib.stop(); }

// ---------------------------------------------------------------- saving
std::string ofApp::stateSig() const { std::stringstream s; for (auto b : show.fxOn) s << b; for (auto b : show.fxDouble) s << b; s << show.launch << show.quantize << show.laserMode << show.zoneMode << show.lock << ' ' << fog.density << ' ' << fog.irregular << ' '; for (int k : show.slot) s << k << ','; for (auto& c : out.cfg) s << c.inService << c.rated << ' ' << c.px << ' ' << c.py << ' ' << c.pz << ' ' << c.aim << ' ' << c.tilt << ' ' << c.scan << c.hung << c.swap; s << ' ' << show.bpm << ' ' << show.fade; for (int i = 0; i < LASERS; i++) { s << ' ' << out.cfg[i].power << out.cfg[i].confirmed << out.cfg[i].confirmedDac; for (auto& z : out.cfg[i].guard.zones) s << ' ' << z.danger << z.x << ',' << z.y << ',' << z.w << ',' << z.h << z.flipX << z.flipY << z.turn; } s << out.lineupLevel; return s.str(); }
void ofApp::save() {
    ofJson j; j["version"] = 4; j["zoneMode"] = show.zoneMode; j["lock"] = show.lock; j["fog"] = {{"density", fog.density}, {"irregular", fog.irregular}}; j["slots"] = std::vector<int>(show.slot, show.slot + SLOTS); for (auto& f : show.bank) j["bank"].push_back({{"type", f.type}, {"name", f.name}, {"rate", f.rate}, {"depth", f.depth}, {"offset", f.offset}, {"detail", f.detail}, {"reverse", f.reverse}}); j["bpm"] = show.bpm; j["fade"] = show.fade; j["launch"] = show.launch; j["quantize"] = show.quantize; j["laserMode"] = show.laserMode; j["lineupLevel"] = out.lineupLevel; j["touchRotation"] = touchIn.rotation;
    for (int i = 0; i < SLOTS; i++) j["fx"].push_back({{"on", show.fxOn[i]}, {"double", show.fxDouble[i]}});
    for (auto& c : show.clips) { if (!c.used) { j["clips"].push_back(nullptr); continue; } ofJson k{{"name", c.name}, {"gen", c.gen}, {"count", c.count}, {"colMode", c.colMode}, {"size", c.size}, {"amount", c.amount}, {"speed", c.speed}, {"hueA", c.hueA}, {"hueB", c.hueB}, {"sat", c.sat}, {"zones", c.zones}, {"span", c.span}}; if (c.ilda()) k["file"] = c.file; j["clips"].push_back(k); }
    for (auto& c : out.cfg) { ofJson l; l["power"] = c.power; l["confirmed"] = c.confirmed; l["confirmedDac"] = c.confirmedDac; l["inService"] = c.inService; l["rated"] = c.rated; l["place"] = {{"x", c.px}, {"y", c.py}, {"z", c.pz}, {"aim", c.aim}, {"tilt", c.tilt}, {"scan", c.scan}, {"hung", c.hung}, {"swap", c.swap}}; l["zones"] = ofJson::array(); for (auto& z : c.guard.zones) l["zones"].push_back({{"danger", z.danger}, {"x", z.x}, {"y", z.y}, {"w", z.w}, {"h", z.h}, {"flipX", z.flipX}, {"flipY", z.flipY}, {"turn", z.turn}}); j["lasers"].push_back(l); }
    const std::string f = ofToDataPath("laserdeck.json", true), tmp = f + ".tmp";
    { std::ofstream o(tmp); o << j.dump(1, ' ', false, ofJson::error_handler_t::replace); if (!o.good()) { out.say("Could not save settings"); return; } }
    std::error_code e; std::filesystem::rename(tmp, f, e); if (e) out.say("Could not save settings");
}
void ofApp::load() {
    for (int i = 0; i < LASERS; i++) out.cfg[i].px = (i - 1.5f) * 3.6f;
    const std::string f = ofToDataPath("laserdeck.json", true); if (!std::filesystem::exists(f)) return;
    try {
        std::ifstream in(f); ofJson j; in >> j;
        Show s; LaserCfg c[LASERS];      // parse everything first: a damaged file changes nothing and leaves zones unconfirmed
        s.setBpm(j.value("bpm", 120.f)); s.fade = ofClamp(j.value("fade", .08f), 0, 1); s.launch = ofClamp(j.value("launch", 0), 0, 2); s.quantize = j.value("quantize", false); s.laserMode = ofClamp(j.value("laserMode", 0), 0, LM_COUNT - 1);
        for (int i = 0; i < SLOTS && i < (int)j["fx"].size(); i++) { s.fxOn[i] = j["fx"][i].value("on", true); s.fxDouble[i] = j["fx"][i].value("double", false); }
        const int P = ROWS * COLS; bool page2 = j.value("version", 1) < 4; for (int i = P; i < 2 * P && i < (int)j["clips"].size(); i++) page2 &= j["clips"][i].is_null();       // older files: an empty page 2 gets the moving clips
        for (size_t i = 0; i < s.clips.size() && i < j["clips"].size(); i++) { if (page2 && (int)i / P == 1) continue; auto& q = j["clips"][i]; Clip k; bool still = false; if (!q.is_null()) { k.used = true; k.name = q.value("name", "Clip"); k.gen = q.value("gen", 0); k.file = q.value("file", ""); if (j.value("version", 1) < 4 && i < ROWS * COLS) { k.name = stillName(k.name); still = true; } if (k.gen != G_ILDA) k.gen = ofClamp(k.gen, 0, G_COUNT - 1); else if (k.file.empty() || k.file.find('/') != std::string::npos) continue; k.count = ofClamp(q.value("count", 5), 1, 12); k.colMode = ofClamp(q.value("colMode", 0), 0, C_COUNT - 1); k.size = ofClamp(q.value("size", .7f), 0, 1); k.amount = ofClamp(q.value("amount", .5f), 0, 1); k.speed = still && k.gen != G_ILDA ? 0 : ofClamp(q.value("speed", 0.f), 0, 2); k.hueA = q.value("hueA", 0.f); k.hueB = q.value("hueB", 0.f); k.sat = ofClamp(q.value("sat", 1.f), 0, 1); k.span = q.value("span", false); if (q.contains("zones")) k.zones = q["zones"]; else { const int old = q.value("lasers", 15); k.zones = 0; for (int L = 0; L < LASERS; L++) if (old >> L & 1) k.zones |= 15 << L * 4; } } s.clips[i] = k; }
        for (int i = 0; i < LASERS; i++) { auto& q = j.at("lasers").at(i); c[i].power = ofClamp(q.at("power").get<float>(), 0, 1); c[i].confirmed = q.at("confirmed"); c[i].confirmedDac = q.at("confirmedDac"); for (auto& z : q.at("zones")) c[i].guard.zones.push_back({z.at("danger"), z.at("x"), z.at("y"), z.at("w"), z.at("h"), z.value("flipX", false), z.value("flipY", false), (int)ofClamp(z.value("turn", 0), 0, 3)});
            c[i].inService = q.value("inService", true); c[i].rated = ofClamp(q.value("rated", 50), 12, 60); c[i].px = (i - 1.5f) * 3.6f; if (q.contains("place")) { auto& p = q["place"]; c[i].px = p.value("x", c[i].px); c[i].py = p.value("y", 1.3f); c[i].pz = p.value("z", 0.f); c[i].aim = p.value("aim", 0.f); c[i].tilt = p.value("tilt", 9.f); c[i].scan = ofClamp(p.value("scan", 48.f), 10, 80); c[i].hung = p.value("hung", false); c[i].swap = p.value("swap", false); } }
        s.zoneMode = ofClamp(j.value("zoneMode", 0), 0, 2); s.lock = j.value("lock", true); if (j.contains("fog")) { fog.density = ofClamp(j["fog"].value("density", .5f), 0, 1); fog.irregular = ofClamp(j["fog"].value("irregular", .3f), 0, 1); }
        if (j.contains("bank")) for (size_t i = 0; i < s.bank.size() && i < j["bank"].size(); i++) { auto& q = j["bank"][i]; FxDef& f = s.bank[i]; f.type = ofClamp(q.value("type", 0), 0, FX_TYPES - 1); f.name = q.value("name", f.name); f.rate = ofClamp(q.value("rate", 1.f), .0625f, 4); f.depth = ofClamp(q.value("depth", 1.f), 0, 1); f.offset = ofClamp(q.value("offset", 0.f), 0, 1); f.detail = ofClamp(q.value("detail", 1.5f), .25f, 8); f.reverse = q.value("reverse", false); }
        bool moved = false;
        if (j.contains("slots")) for (size_t i = 0; i < SLOTS && i < j["slots"].size(); i++) s.slot[i] = ofClamp(j["slots"][i].get<int>(), 0, BANK - 1);
        if (j.value("version", 1) < 4) { const int was[SLOTS] = {0, 1, 4, 6, 12, 11, 20, 24}; moved = std::equal(was, was + SLOTS, s.slot); if (moved) std::copy(FACTORY_SLOTS, FACTORY_SLOTS + SLOTS, s.slot); }     // faders nobody had changed get the new movement FX
        if (moved) for (int i = 0; i < SLOTS; i++) if (FACTORY_SLOTS[i] != std::vector<int>{0, 1, 4, 6, 12, 11, 20, 24}[i]) { s.fxDouble[i] = false; s.fxOn[i] = true; }
        show = s; for (int i = 0; i < LASERS; i++) out.cfg[i] = c[i]; out.lineupLevel = ofClamp(j.value("lineupLevel", .12f), 0, .4f); touchIn.rotation = j.value("touchRotation", 0);
    } catch (std::exception& e) { std::error_code x; std::filesystem::copy_file(f, f + ".damaged", std::filesystem::copy_options::overwrite_existing, x); out.say("Settings file was damaged, so defaults are loaded. Check your zones"); }
}

// ---------------------------------------------------------------- pointers
void ofApp::pDown(int id, float x, float y, bool right) {
    if (setupMode && id >= 0 && y < ofGetHeight() - 56 * S) { bool first = true; for (auto& p : ptrs) if (p.id >= 0 && p.down) first = false; if (first) ofGetMainLoop()->getCurrentWindow()->events().notifyMousePressed(x, y, 0); }   // ofxLaser's panels only know a mouse
    pUp(id); ptrs.push_back(Ptr()); Ptr& p = ptrs.back(); p.id = id; p.x = p.px = p.sx = x / S; p.y = p.py = p.sy = y / S; p.down = p.pressed = true; p.right = right;
}
void ofApp::pMove(int id, float x, float y) { for (auto& p : ptrs) if (p.id == id && p.down) { p.x = x / S; p.y = y / S; if (setupMode && id >= 0) ofGetMainLoop()->getCurrentWindow()->events().notifyMouseDragged(x, y, 0); } }
void ofApp::pUp(int id) { for (auto& p : ptrs) if (p.id == id && p.down) { p.down = false; p.released = true; if (setupMode && id >= 0) ofGetMainLoop()->getCurrentWindow()->events().notifyMouseReleased(p.x * S, p.y * S, 0); } }
ofApp::Ptr* ofApp::hit(ofRectangle r, bool right) { for (auto& p : ptrs) if (p.pressed && p.right == right && p.hot.empty() && r.inside(p.sx, p.sy)) return &p; return nullptr; }
ofApp::Ptr* ofApp::held(const std::string& id) { for (auto& p : ptrs) if (p.hot == id) return &p; return nullptr; }

// ---------------------------------------------------------------- widgets
void ofApp::text(const std::string& s, float x, float y, int size, ofColor c, int align, float maxW) {
    auto& f = fonts[size]; if (!f.isLoaded() || s.empty()) return; std::string t = s; for (auto& ch : t) if ((unsigned char)ch < 32 || (unsigned char)ch > 126) ch = '?';
    float w = f.stringWidth(t) / S; if (maxW > 0) while (w > maxW && t.size() > 3) { t = t.substr(0, t.size() - 3) + ".."; w = f.stringWidth(t) / S; }
    if (align == 1) x -= w / 2; else if (align == 2) x -= w;
    ofSetColor(c); ofPushMatrix(); ofScale(1 / S, 1 / S); f.drawString(t, std::round(x * S), std::round(y * S)); ofPopMatrix();
}
bool ofApp::button(ofRectangle r, const std::string& label, bool on, ofColor onCol, int size) {
    Ptr* p = hit(r); if (p) p->hot = "button"; bool lit = false; for (auto& q : ptrs) lit |= q.down && q.hot == "button" && r.inside(q.sx, q.sy);
    ofSetColor(on ? onCol : lit ? ofColor(84, 90, 106) : hover(r) ? ofColor(52, 56, 66) : PAD); ofDrawRectRounded(r, 4); text(label, r.getCenter().x, r.getCenter().y + size * .36f, size, on ? ofColor(12, 14, 16) : TXT, 1, r.width - 6); return p;
}
bool ofApp::slider(const std::string& id, ofRectangle r, float& v, ofColor c, bool vertical, bool relative) {
    if (Ptr* p = hit(r)) p->hot = id; const float before = v;
    if (Ptr* p = held(id)) if (p->down || p->released) { if (relative) v = ofClamp(v + (vertical ? (p->py - p->y) / r.height : (p->x - p->px) / r.width), 0, 1); else v = vertical ? ofClamp((r.getBottom() - 6 - p->y) / (r.height - 12), 0, 1) : ofClamp((p->x - r.x - 6) / (r.width - 12), 0, 1); }
    ofSetColor(PAD); ofDrawRectRounded(r, 4); ofSetColor(c, 190); const bool h = held(id);
    if (vertical) { const float y = r.getBottom() - r.height * v; ofDrawRectRounded(r.x, y, r.width, r.getBottom() - y, 4); ofSetColor(h ? ofColor(255) : TXT); ofDrawRectangle(r.x, ofClamp(y - 3, r.y, r.getBottom() - 6), r.width, 6); }
    else { ofDrawRectRounded(r.x, r.y, r.width * v, r.height, 4); ofSetColor(h ? ofColor(255) : TXT); ofDrawRectangle(ofClamp(r.x + r.width * v - 2.5f, r.x, r.getRight() - 5), r.y, 5, r.height); }
    return v != before;
}
void ofApp::knob(const std::string& id, ofRectangle r, const std::string& label, float& v, float def, ofColor c, bool bi) {
    if (Ptr* p = hit(r)) { p->hot = id; double& t = lastTapAt[id]; if (ofGetElapsedTimef() - t < .35) v = def; t = ofGetElapsedTimef(); }       // double tap = default
    if (hit(r, true)) v = def;
    if (Ptr* p = held(id)) v = ofClamp(v + (p->py - p->y + p->x - p->px) / 170.f, 0, 1);
    const float cx = r.getCenter().x, cy = r.y + 24;
    auto arc = [&](float a, float b, ofColor k) { ofMesh m; m.setMode(OF_PRIMITIVE_TRIANGLE_STRIP); const int n = 20; for (int i = 0; i <= n; i++) { float d = ofDegToRad(135 + 270 * ofLerp(a, b, (float)i / n)); m.addVertex({cx + 21 * cosf(d), cy + 21 * sinf(d), 0}); m.addVertex({cx + 16 * cosf(d), cy + 16 * sinf(d), 0}); } ofSetColor(k); m.draw(); };
    arc(0, 1, LINE); if (bi) arc(std::min(.5f, v), std::max(.5f, v), c); else arc(0, v, c);
    float d = ofDegToRad(135 + 270 * v); ofSetColor(TXT); ofDrawCircle(cx + 10 * cosf(d), cy + 10 * sinf(d), 3); text(label, cx, r.y + 57, 10, held(id) ? TXT : DIM, 1);
}
void ofApp::drawFrame(const Frame& f, float cx, float cy, float w, float h, float b) {
    ofMesh m; m.setMode(OF_PRIMITIVE_LINES);
    for (auto& p : f) { if (p.dot()) { ofSetColor(toOf(p.c[0], b)); ofDrawRectangle(cx + p.p[0].x * w - 1.6f, cy + p.p[0].y * h - 1.6f, 3.2f, 3.2f); continue; }
        if (p.raw) { for (size_t i = 1; i < p.p.size(); i++) { if (p.c[i].peak() < .01f) continue; const float dot = std::hypot(p.p[i].x - p.p[i - 1].x, p.p[i].y - p.p[i - 1].y) < .003f ? 1.2f : 0; for (size_t k : {i - 1, i}) { m.addVertex({cx + p.p[k].x * w + (k == i ? dot : -dot), cy + p.p[k].y * h, 0}); m.addColor(toOf(p.c[i], b)); } } continue; }
        for (size_t i = 1; i < p.p.size(); i++) for (size_t k : {i - 1, i}) { m.addVertex({cx + p.p[k].x * w, cy + p.p[k].y * h, 0}); m.addColor(toOf(p.c[k], b)); } }
    ofSetColor(255); m.draw();
}

// ---------------------------------------------------------------- draw
// The laser stream updates every pass. The interface is drawn into a buffer only
// as often as the machine can afford (10 to 30 times a second), so a busy screen
// on a small computer never slows the lasers down.
void ofApp::draw() {
    if (noUi) return;
    const double t0 = ofGetElapsedTimef(); if (uiDrawn) { uiCost = uiCost * .7f + (float)std::min(.2, t0 - uiAt) * .3f; uiDrawn = false; }
    if (setupMode) { ofFill(); ofEnableAlphaBlending(); drawUi(); return; }
    if (!ui.isAllocated() || (int)ui.getWidth() != ofGetWidth() || (int)ui.getHeight() != ofGetHeight()) { ofFboSettings f; f.width = std::max(16, ofGetWidth()); f.height = std::max(16, ofGetHeight()); f.internalformat = GL_RGBA8; f.numSamples = 0; ui.allocate(f); uiAt = -1; }
    if (uiAt < 0 || t0 - uiAt >= ofClamp(uiCost * 2.f, 1 / 31.f, .1f)) { if (!(big && bigPage == PG_ZONES)) { const ofRectangle v = roomRect(); view3d({v.x * S, v.y * S, v.width * S, v.height * S}); } ui.begin(); ofClear(BG); ofFill(); ofEnableAlphaBlending(); ofDisableDepthTest(); drawUi(); ui.end(); uiAt = t0; uiDrawn = true; }
    ofDisableAlphaBlending(); ofSetColor(255); ui.draw(0, 0); ofEnableAlphaBlending();
}

void ofApp::drawUi() {
    S = std::min(ofGetWidth() / 1600.f, ofGetHeight() / 900.f);
    if (std::fabs(S - fontS) > .01f) { fontS = S; for (int z : {10, 12, 14, 24}) { ofTrueTypeFontSettings f(z >= 14 ? "fonts/Inter-Bold.otf" : "fonts/Inter-Medium.otf", std::max(5, (int)std::lround((z + (z == 10 ? 1 : 0)) * S))); f.dpi = 72; f.antialiased = true; f.addRanges(ofAlphabet::Latin); fonts[z].load(f); } }
    if (setupMode) {
        out.drawUI(); ofPushMatrix(); ofScale(S, S); const float y = 900 - 52; ofSetColor(PANEL); ofDrawRectangle(0, y, ofGetWidth() / S, 52);
        if (button({10, y + 6, 170, 40}, "Back to show", true, BLUE)) { setupMode = false; out.setGuiVisible(false); out.neutralAll(); }
        text("ofxLaser's own panels: colour balance and scan profiles. Zones still apply. Position settings here are reset when you leave.", 196, y + 31, 12, DIM);
        const bool sure = ofGetElapsedTimef() - quitAt < 3; if (button({1240, y + 6, 160, 40}, sure ? "Tap again to close" : "Close LaserDeck", sure, AMBER)) { if (sure) ofExit(); quitAt = ofGetElapsedTimef(); }
        if (button({1410, y + 6, 180, 40}, out.anyArmed() ? "DISARM" : "Disarmed", out.anyArmed(), RED, 14)) out.disarmAll();
        ofPopMatrix();
    } else {
        ofPushMatrix(); ofScale(S, S); ofSetLineWidth(1);
        if (!(big && bigPage == PG_ZONES)) {
            const ofRectangle v = roomRect();
            ofDisableAlphaBlending(); ofSetColor(255); if (room.isAllocated()) room.draw(v); ofEnableAlphaBlending(); text("Audience view", v.x + 10, v.y + 18, 10, DIM);
            ofSetColor(BG, 215); ofDrawRectRounded(v.getRight() - 416, v.y + 2, 412, 36, 4); ofDrawRectRounded(v.x + 4, v.y + 4, 92, 21, 4); text("Audience view", v.x + 10, v.y + 18, 10, DIM);
            text("Fog", v.getRight() - 382, v.y + 24, 10, DIM, 2); slider("fogd", {v.getRight() - 374, v.y + 6, 130, 28}, fog.density, ofColor(150, 156, 168)); text("Irregularity", v.getRight() - 148, v.y + 24, 10, DIM, 2); slider("fogi", {v.getRight() - 140, v.y + 6, 130, 28}, fog.irregular, ofColor(150, 156, 168));
            if (Ptr* p = hit(v)) p->hot = "cam"; if (fog.density < .01f) text("No fog: beams are invisible in the air", v.getCenter().x, v.getCenter().y, 12, DIM, 1); if (show.master < .01f && !out.lineup && out.pattern < 0) text("Master is at zero", v.getCenter().x, v.getBottom() - 16, 12, AMBER, 1);
        }
        if (!(big && bigPage == PG_GALVO)) out.pattern = -1; out.patternLaser = out.selLaser;
        topBar(); clipGrid(); knobs(); faders();
        if (big) setupPages();
        else {
            const char* tabs[] = {"Lasers", "Edit clip", "FX bank", "ILDA files"}; for (int i = 0; i < 4; i++) if (button({806.f + i * 132, 402, 126, 34}, tabs[i], tab == i, BLUE)) { tab = i; typing = false; if (i == 3) lib.rescan(); }
            if (button({1440, 402, 150, 34}, "Setup", false, BLUE, 14)) { big = true; typing = false; }
            if (tab == 0) laserPanel(); else if (tab == 1) clipPanel(); else if (tab == 2) fxPanel(); else filePanel();
        }
        ofPopMatrix();
    }
    for (auto& p : ptrs) if (p.released) { drags.erase(p.id); auto i = padHeld.find(p.id); if (i != padHeld.end()) { show.release(i->second); padHeld.erase(i); } }
    ptrs.erase(std::remove_if(ptrs.begin(), ptrs.end(), [](const Ptr& p) { return !p.down; }), ptrs.end());
    for (auto& p : ptrs) { p.pressed = false; p.px = p.x; p.py = p.y; }
}

void ofApp::topBar() {
    const bool armed = out.anyArmed(); int n = 0; for (bool b : out.wantArmed) n += b;
    ofSetColor(armed ? ofColor(74, 18, 20) : PANEL); ofDrawRectangle(0, 0, 1600, 60); text("LaserDeck", 12, 38, 24, TXT);
    if (button({160, 8, 142, 44}, armed ? "ARMED  " + ofToString(n) + " of 4" : "ARM", armed, RED, 14)) { if (armed) out.disarmAll(); else out.armAll(); }
    if (button({308, 8, 116, 44}, "BLACKOUT", show.blackout, AMBER, 14)) show.blackout = !show.blackout;
    if (button({430, 8, 98, 44}, "LINE-UP", out.lineup, GREEN, 14)) out.setLineup(!out.lineup);
    text(ofToString(show.bpm, 1), 612, 39, 24, TXT, 2); text("BPM", 616, 39, 12, DIM);
    if (button({650, 8, 70, 44}, "TAP", fract((float)std::fmod(show.beat, 1024.0)) < .15f, BLUE, 14)) show.tap(ofGetElapsedTimef());
    if (button({726, 8, 66, 44}, "LOCK", show.lock, GREEN, 14)) show.lock = !show.lock;
    std::string note = lib.busy() ? "Reading ILDA files: " + ofToString(lib.busy()) + " left" : ofGetElapsedTimef() - out.noticeAt < 7 ? out.notice : out.lineup ? "Line-up: outlines only, low power. Green = safe edge, red = danger edge" : "";
    if (!note.empty()) text(note, 806, 26, 12, AMBER, 0, 730);
    text(midi.status + (midi.connected && !apc.masterCaught ? ". Pull the master fader to the bottom to take control" : "") + (touchIn.active() || touchIn.status[0] == 'T' ? "   " + touchIn.status : ""), 806, note.empty() ? 35 : 46, 12, midi.connected && !apc.masterCaught ? AMBER : DIM, 0, 700);
    text(ofToString(ofGetFrameRate(), 0) + " Hz", 1588, 35, 12, DIM, 2);
}

void ofApp::clipGrid() {
    const float X = 10, Y = 104, W = 84, H = 58; const bool select = (tab == 1 || tab == 3) && !big;
    if (button({X, 66, 44, 32}, "<", false, BLUE, 14)) show.page = std::max(0, show.page - 1);
    text("Page " + ofToString(show.page + 1) + " of " + ofToString(PAGES), X + 96, 87, 12, TXT, 1); if (button({X + 148, 66, 44, 32}, ">", false, BLUE, 14)) show.page = std::min(PAGES - 1, show.page + 1);
    const char* lm[] = {"Layer", "Solo", "Flash"}; for (int i = 0; i < 3; i++) if (button({X + 204 + i * 74, 66, 70, 32}, lm[i], show.launch == i, GREEN)) show.launch = i;
    if (button({X + 432, 66, 114, 32}, "On the beat", show.quantize, GREEN)) show.quantize = !show.quantize;
    if (button({X + 552, 66, 116, 32}, "Stop all", false, RED)) show.stopAll();
    if (select) text("tap = pick a pad", X + 780, 87, 10, BLUE, 2);
    // clips that move by themselves show it here all the time, playing or not
    auto turn = [&](const Clip& k, const PadState& p) { return !k.moves() ? 0.f : p.level > 0 ? p.phase : (float)std::fmod(show.clock() * k.cyclesPerBeat(show.lock ? show.bpm : 120.f) * show.speedMultiplier(), 4096.0); };
    for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) {
        const int i = Show::idx(show.page, r, c); const Clip& k = show.clips[i]; const PadState& p = show.pads[i]; ofRectangle q(X + c * W, Y + r * H, W - 4, H - 4);
        ofSetColor(p.target > 0 ? ofColor(24, 72, 42) : hover(q) ? ofColor(46, 50, 59) : k.used ? PAD : ofColor(20, 22, 26)); ofDrawRectRounded(q, 4);
        if (k.used) {
            const float b = p.level > 0 ? 1 : .7f, wide = k.gen == G_SHEET || k.gen == G_WAVE || k.gen == G_DOUBLEWAVE || k.gen == G_ZIGZAG || k.gen == G_FINGERS || k.gen == G_RAIN || k.gen == G_FAN || k.gen == G_GRID || k.gen == G_ORBIT || k.gen == G_SPARKLE ? 1.7f : 1; const float cx = q.getCenter().x, cy = q.y + 21;
            if (k.ilda() && (!k.anim || !k.anim->ok())) text(k.anim ? "missing" : "loading", cx, cy + 4, 10, k.anim ? RED : DIM, 1);
            else if (k.ilda()) drawFrame(k.anim->film.empty() ? k.anim->thumb : k.anim->film[std::min(k.anim->film.size() - 1, (size_t)(fract(turn(k, p)) * k.anim->film.size()))], cx, cy, 19, 19, b);
            else drawFrame(generate(k, turn(k, p)), cx, cy, 19 * wide, 19, b);
            text(k.name, cx, q.getBottom() - 4, 10, p.level > 0 ? TXT : DIM, 1, W - 8);
        }
        if (p.queued && fract((float)std::fmod(show.beat, 1024.0) * 2) < .5f) { ofNoFill(); ofSetColor(GREEN); ofDrawRectRounded(q, 4); ofFill(); }
        if (select && editClip == i) { ofNoFill(); ofSetColor(BLUE); ofSetLineWidth(2 * S); ofDrawRectRounded(q, 4); ofFill(); ofSetLineWidth(1); }
        if (hit(q, true)) { editClip = i; tab = 1; typing = false; }
        if (Ptr* t = hit(q)) { t->hot = "pad"; if (select) { editClip = i; typing = false; } else { show.press(i); if (show.launch == LAUNCH_FLASH) padHeld[t->id] = i; } }
    }
    for (int c = 0; c < COLS; c++) { bool any = false; for (size_t i = c; i < show.pads.size(); i += COLS) any |= show.playing((int)i); if (button({X + c * W, 396, W - 4, 28}, any ? "stop" : "", any, ofColor(150, 156, 168), 10)) show.stopColumn(c); }
    for (int r = 0; r < 5; r++) for (int k = 0; k < 2; k++) {
        const int p = r + k * 5; ofRectangle q(X + 8 * W + k * 54, Y + r * H, 50, H - 4); const bool on = show.palette == p; Col c = paletteCol(p);
        ofSetColor(p == PAL_CLIP || p == PAL_RAINBOW ? PAD : toOf(c, on ? 1 : .32f)); ofDrawRectRounded(q, 4);
        if (p == PAL_RAINBOW) for (int s = 0; s < 6; s++) { ofSetColor(toOf(hsv(s / 6.f, 1, on ? 1 : .4f))); ofDrawRectangle(q.x + 3 + s * 7.3f, q.y + 3, 7.3f, q.height - 22); }
        if (on) { ofNoFill(); ofSetColor(TXT); ofSetLineWidth(2 * S); ofDrawRectRounded(q, 4); ofFill(); ofSetLineWidth(1); }
        text(ofToLower(paletteName(p)), q.getCenter().x, q.getBottom() - 5, 10, on && p != PAL_CLIP && p != PAL_RAINBOW && p != PAL_BLUE ? ofColor(0) : TXT, 1, 50);
        if (Ptr* t = hit(q)) { t->hot = "pal"; show.palette = p; }
    }
    if (button({X + 8 * W, 396, 104, 28}, "clip colours", show.palette == PAL_CLIP, ofColor(150, 156, 168), 10)) show.palette = PAL_CLIP;
}

void ofApp::knobs() {
    const float X = 10, W = 84;
    for (int i = 0; i < TW_COUNT; i++) knob("tw" + ofToString(i), {X + i * W, 432, W - 4, 62}, tweakName(i), show.tweak[i], tweakDefault(i), BLUE, tweakDefault(i) == .5f);
    for (int i = 0; i < 4; i++) knob("ll" + ofToString(i), {X + i * W, 496, W - 4, 62}, "LASER " + ofToString(i + 1), show.laserLevel[i], 1, GREEN, false);
    for (int i = 0; i < SP_COUNT; i++) knob("sp" + ofToString(i), {X + (i + 4) * W, 496, W - 4, 62}, spreadName(i), show.spread[i], 0, AMBER, false);
    if (button({X + 8 * W, 436, 104, 40}, "Reset knobs", false, BLUE)) show.resetTweaks();
    text("Fade " + ofToString(show.fade * 4, 1) + " s", X + 8 * W, 512, 10, DIM); slider("fade", {X + 8 * W, 520, 104, 32}, show.fade, BLUE);
    if (button({X + 8 * W, 562, 104, 32}, show.zoneMode == ZM_CLIP ? "Zones: as clip" : show.zoneMode == ZM_EACH ? "Zones: each" : "Zones: across", show.zoneMode != ZM_CLIP, AMBER, 10)) show.zoneMode = (show.zoneMode + 1) % 3;
    for (int i = 0; i < 4; i++) if (button({X + i * W, 562, W - 4, 32}, "Laser " + ofToString(i + 1), show.laserOn[i], GREEN)) show.laserOn[i] = !show.laserOn[i];
    for (int i = 0; i < LM_COUNT; i++) if (button({X + (i + 4) * W, 562, W - 4, 32}, laserModeName(i), show.laserMode == i, AMBER, 10)) show.laserMode = i;
}

void ofApp::faders() {
    const float X = 10, W = 84, Y = 620, H = 272;
    for (int i = 0; i < SLOTS; i++) {
        const float x = X + i * W; const bool live = show.fxAmount(i) > .01f; text(show.fxDef(i).name, x + 40, 613, 12, live ? AMBER : TXT, 1, W - 4); if (Ptr* p = hit({x, 597, W - 4, 21})) { p->hot = "fxname"; editFx = show.slot[i]; tab = 2; big = false; }
        slider("fx" + ofToString(i), {x, Y, 40, H}, show.fx[i], show.fxOn[i] ? AMBER : ofColor(90, 94, 104), true);
        const float bx = x + 43, bh = (H - 8) / 3; if (button({bx, Y, 37, bh}, "on", show.fxOn[i], AMBER)) show.fxOn[i] = !show.fxOn[i];
        const std::string id = "fl" + ofToString(i); ofRectangle f(bx, Y + bh + 4, 37, bh); if (Ptr* p = hit(f)) p->hot = id;
        if (Ptr* p = held(id)) show.fxFlash[i] = p->down;                              // full while a finger is on it
        ofSetColor(show.fxFlash[i] ? AMBER : PAD); ofDrawRectRounded(f, 4); text("flash", f.getCenter().x, f.getCenter().y + 4, 10, show.fxFlash[i] ? ofColor(12) : TXT, 1);
        if (button({bx, Y + 2 * (bh + 4), 37, bh}, "x2", show.fxDouble[i], BLUE)) show.fxDouble[i] = !show.fxDouble[i];
    }
    // the master moves by how far you drag, so a stray touch cannot jump it to full
    const float x = X + 8 * W; text("MASTER " + ofToString(show.master * 100, 0), x + 52, 613, 12, TXT, 1); slider("master", {x + 6, Y, 92, H}, show.master, ofColor(236, 238, 242), true, true);
}

// Stylised room: four projectors on the stage, seen from the audience. Drawn
// from the final point stream, so a blanked danger zone is missing here too.
void ofApp::view3d(ofRectangle v) {
    // three quarters of the screen's resolution: half the fill work, hard to see in haze
    v.set(0, 0, std::max(16.f, std::round(v.width * .75f)), std::max(16.f, std::round(v.height * .75f)));
    if (!room.isAllocated() || room.getWidth() != v.width || room.getHeight() != v.height) { ofFboSettings f; f.width = v.width; f.height = v.height; f.internalformat = GL_RGBA8; f.numSamples = 0; room.allocate(f); }
    room.begin(); ofClear(6, 7, 10, 255); ofPushStyle();
    if (Ptr* p = held("cam")) { yaw = ofClamp(yaw - (p->x - p->px) * .3f, -80, 80); pitch = ofClamp(pitch + (p->y - p->py) * .3f, -2, 60); }
    ofCamera cam; cam.setNearClip(.1f); cam.setFarClip(200); cam.setFov(44); const float ya = ofDegToRad(yaw), pa = ofDegToRad(pitch); glm::vec3 at(0, 2.6f, 0);
    cam.setPosition(at + dist * glm::vec3(sin(ya) * cos(pa), sin(pa), cos(ya) * cos(pa))); cam.lookAt(at, {0, 1, 0}); cam.begin(v);
    ofDisableDepthTest(); ofMesh floor; floor.setMode(OF_PRIMITIVE_LINES); const ofFloatColor g(.13f, .14f, .17f); auto ln = [&](glm::vec3 a, glm::vec3 b) { floor.addVertex(a); floor.addVertex(b); floor.addColor(g); floor.addColor(g); }; for (int i = -10; i <= 10; i++) { ln({i, 0, -3}, {i, 0, 12}); ln({-10, 0, i * .75f + 4.5f}, {10, 0, i * .75f + 4.5f}); } floor.draw();
    ofEnableBlendMode(OF_BLENDMODE_ADD); const float ft = std::fmod(ofGetElapsedTimef(), 36000.f); ofFloatColor lit(0, 0, 0);
    for (int L = 0; L < LASERS; L++) {
        const LaserCfg& C = out.cfg[L]; const glm::vec3 o(C.px, C.py, C.pz - 1.5f); const float HALF = ofDegToRad(C.scan / 2), ct = cosf(ofDegToRad(C.tilt)), st = sinf(ofDegToRad(C.tilt)), cy = cosf(ofDegToRad(C.aim)), sy = sinf(ofDegToRad(C.aim));
        auto dir = [&](float x, float y) { float a = (x / 400 - 1) * HALF * (C.swap ? -1 : 1), b = -(y / 400 - 1) * HALF; if (C.hung) { a = -a; b = -b; } glm::vec3 d(sinf(a) * cosf(b), sinf(b), cosf(a) * cosf(b)); d = {d.x, d.y * ct + d.z * st, d.z * ct - d.y * st}; return glm::vec3(d.x * cy + d.z * sy, d.y, d.z * cy - d.x * sy); };
        ofSetColor(!C.inService ? ofColor(60, 34, 34) : out.wantArmed[L] ? RED : big && bigPage == PG_PLACE && L == out.selLaser ? BLUE : ofColor(70, 74, 84)); ofPushMatrix(); ofTranslate(o - dir(400, 400) * .25f); ofRotateYDeg(C.aim); ofRotateXDeg(-C.tilt); ofDrawBox(0, 0, 0, .5f, .3f, .45f); ofPopMatrix(); if (!C.inService) continue;
        ofMesh tri, beam; tri.setMode(OF_PRIMITIVE_TRIANGLES); beam.setMode(OF_PRIMITIVE_LINES); auto& p = out.live[L]; float dwell = 0; const float crowd = ofClamp(700.f / std::max<size_t>(1, p.size()), .3f, 1.f), gain = std::min(6.f, .9f / std::max(.12f, std::sqrt(std::max(.0001f, out.lineup ? out.lineupLevel * .6f : out.pattern >= 0 && L == out.patternLaser ? out.patternLevel * .6f : show.master * C.power))));
        std::array<float, Fog::N> kept{}; size_t last = (size_t)-1;      // neighbouring slivers share an edge
        size_t a = 0;       // short steps are merged into one sliver: same picture, a fraction of the work
        for (size_t i = 1; i < p.size(); i++) {
            const GPoint& b = p[i]; ofFloatColor c(std::min(1.f, b.r / 255 * gain), std::min(1.f, b.g / 255 * gain), std::min(1.f, b.b / 255 * gain)); if (c.r + c.g + c.b < .02f) { dwell = 0; a = i; continue; }
            const float step = std::hypot(b.x - p[i - 1].x, b.y - p[i - 1].y); if (step < 1.5f) { if (++dwell == 3) { glm::vec3 d = dir(b.x, b.y); auto f = fog.along(o, d, ft); for (int q = 1; q < Fog::N; q++) for (int e = q - 1; e <= q; e++) { beam.addVertex(o + d * Fog::R[e]); beam.addColor(c * std::min(1.f, f[e])); } } } else dwell = 0;
            const float d = std::hypot(b.x - p[a].x, b.y - p[a].y); const bool end = i + 1 == p.size() || p[i + 1].r + p[i + 1].g + p[i + 1].b < 1; if (d < 1.5f || (d < 16 && !end)) continue;
            const float k = ofClamp(5.f * (i - a) / d, .08f, .8f) * .5f * crowd; const glm::vec3 da = dir(p[a].x, p[a].y), db = dir(b.x, b.y); const size_t a0 = a; a = i;
            const auto fa = a0 == last ? kept : fog.along(o, da, ft), fb = fog.along(o, db, ft); kept = fb; last = i; const ofIndexType v0 = (ofIndexType)tri.getNumVertices(); lit += c * k;
            for (int q = 0; q < Fog::N; q++) { tri.addVertex(o + da * Fog::R[q]); tri.addColor(c * (k * fa[q])); tri.addVertex(o + db * Fog::R[q]); tri.addColor(c * (k * fb[q])); }
            for (ofIndexType q = 0; q + 1 < Fog::N; q++) { const ofIndexType u = v0 + q * 2; for (ofIndexType w : {0, 2, 3, 0, 3, 1}) tri.addIndex(u + w); }
        }
        ofSetColor(255); tri.draw(); ofSetLineWidth(2 * S); beam.draw(); ofSetLineWidth(1);
        if (L == out.selLaser && (big || tab == 0)) for (auto& z : out.cfg[L].guard.zones) {
            ofPolyline f; for (int e = 0; e < 4; e++) for (int s = 0; s < 6; s++) { float t = s / 6.f, x = z.x + z.w * (e == 0 ? t : e == 1 ? 1 : e == 2 ? 1 - t : 0), y = z.y + z.h * (e == 0 ? 0 : e == 1 ? t : e == 2 ? 1 : 1 - t); f.addVertex(o + dir(x, y) * 9.f); } f.close(); ofSetColor(z.danger ? RED : GREEN, z.danger ? 210 : 90); f.draw();
        }
    }
    ofDisableBlendMode(); ofEnableAlphaBlending(); cam.end();
    { ofEnableBlendMode(OF_BLENDMODE_ADD); const float h = .005f * fog.density * fog.density; ofSetColor(ofFloatColor(std::min(.2f, lit.r * h), std::min(.2f, lit.g * h), std::min(.2f, lit.b * h))); ofDrawRectangle(0, 0, v.width, v.height); ofEnableAlphaBlending(); }     // thick fog lights up the whole room
    ofPopStyle(); room.end();
}

// The scanner field with its zones. grab = how close to a corner a finger must land.
void ofApp::field(int L, ofRectangle f, float grab) {
    LaserCfg& c = out.cfg[L]; auto& zs = c.guard.zones; const bool sel = out.selLaser == L; const float k = f.width / 800;
    ofSetColor(8, 9, 12); ofDrawRectangle(f);
    for (int z = 0; z < (int)zs.size(); z++) { auto& q = zs[z]; ofRectangle r(f.x + q.x * k, f.y + q.y * k, q.w * k, q.h * k); const bool on = sel && out.selZone == z; ofSetColor(q.danger ? RED : GREEN, q.danger ? (on ? 110 : 70) : (on ? 34 : 18)); ofDrawRectangle(r); ofNoFill(); ofSetColor(q.danger ? RED : GREEN, on ? 255 : 150); ofSetLineWidth((on ? 2 : 1) * S); ofDrawRectangle(r); ofFill(); ofSetLineWidth(1); if (on) { const float h = std::max(7.f, grab * .55f); ofSetColor(TXT); ofDrawRectangle(ofClamp(r.x - h / 2, f.x, f.getRight() - h), ofClamp(r.y - h / 2, f.y, f.getBottom() - h), h, h); ofDrawRectangle(ofClamp(r.getRight() - h / 2, f.x, f.getRight() - h), ofClamp(r.getBottom() - h / 2, f.y, f.getBottom() - h), h, h); } }
    ofMesh m; m.setMode(OF_PRIMITIVE_LINES); auto& p = out.live[L]; { for (auto& z : out.zoneList(true)) if (z.laser == L) { auto& q = zs[z.zone]; text(Output::zoneName(z), f.x + (q.x + q.w) * k - 5, f.y + q.y * k + (big ? 26 : 16), 10, GREEN, 2); } }
    const float g = out.lineup || (out.pattern >= 0 && L == out.patternLaser) ? 6 : std::min(8.f, 1.f / std::max(.05f, show.master * c.power));
    for (size_t i = 1; i < p.size(); i++) { ofFloatColor q(std::min(1.f, p[i].r / 255 * g), std::min(1.f, p[i].g / 255 * g), std::min(1.f, p[i].b / 255 * g)); if (q.r + q.g + q.b < .01f) continue; bool dot = std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y) < 1; m.addVertex({f.x + (dot ? p[i].x - 6 : p[i - 1].x) * k, f.y + p[dot ? i : i - 1].y * k, 0}); m.addVertex({f.x + (dot ? p[i].x + 6 : p[i].x) * k, f.y + p[i].y * k, 0}); m.addColor(q); m.addColor(q); }
    ofSetLineWidth(2 * S); ofSetColor(255); m.draw(); ofSetLineWidth(1);
    if (Ptr* t = hit({f.x - 4, f.y - 4, f.width + 8, f.height + 8})) {
        t->hot = "zone"; const float X = (t->x - f.x) / k, Y = (t->y - f.y) / k, G = grab / k; int hitZ = -1, part = 0;
        auto test = [&](int z) { auto& q = zs[z]; const float br = std::hypot(X - q.x - q.w, Y - q.y - q.h), tl = std::hypot(X - q.x, Y - q.y); if (br < G && br <= tl) { hitZ = z; part = 2; } else if (tl < G) { hitZ = z; part = 1; } else if (X > q.x && X < q.x + q.w && Y > q.y && Y < q.y + q.h) { hitZ = z; part = 0; } };
        if (sel && out.selZone >= 0 && out.selZone < (int)zs.size()) { test(out.selZone); if (!part) hitZ = -1; }               // the selected zone's corners win
        for (int pass = 0; pass < 2 && hitZ < 0; pass++) for (int z = (int)zs.size() - 1; z >= 0 && hitZ < 0; z--) if (zs[z].danger == (pass == 0)) test(z);
        if (!sel) { hitZ = -1; for (int z = (int)zs.size() - 1; z >= 0 && hitZ < 0; z--) if (zs[z].danger) test(z); }
        out.selLaser = L; out.selZone = hitZ; if (hitZ >= 0) drags[t->id] = {L, hitZ, part};
    }
    for (auto& t : ptrs) { auto d = drags.find(t.id); if (t.hot != "zone" || d == drags.end() || d->second.laser != L || d->second.zone >= (int)zs.size() || (t.x == t.px && t.y == t.py)) continue;
        if (std::hypot(t.x - t.sx, t.y - t.sy) < 4) { continue; }                                                              // a tap is not a drag
        const float dx = (t.x - t.px) / k, dy = (t.y - t.py) / k; auto& q = zs[d->second.zone]; const float r = q.x + q.w, b = q.y + q.h;
        if (d->second.part == 0) { q.x = ofClamp(q.x + dx, 0, 800 - q.w); q.y = ofClamp(q.y + dy, 0, 800 - q.h); }
        else if (d->second.part == 1) { q.x = ofClamp(q.x + dx, 0, r - 30); q.y = ofClamp(q.y + dy, 0, b - 30); q.w = r - q.x; q.h = b - q.y; }
        else { q.w = ofClamp(q.w + dx, 30, 800 - q.x); q.h = ofClamp(q.h + dy, 30, 800 - q.y); }
        out.zonesChanged(L);
    }
}

void ofApp::laserPanel() {
    for (int L = 0; L < LASERS; L++) {
        const float x = SIDE.x + L * 198, y = SIDE.y, Q = 190; auto l = out.getLaser(L); LaserCfg& c = out.cfg[L]; const bool ok = out.zonesOk(L);
        ofSetColor(PANEL); ofDrawRectRounded(x, y, Q, SIDE.height, 4);
        ofSetColor(out.wantArmed[L] ? RED : !l->hasDac() || !c.inService ? ofColor(80, 84, 94) : out.dacGood(L) ? GREEN : AMBER); ofDrawCircle(x + 13, y + 20, 6); text("Laser " + ofToString(L + 1), x + 25, y + 25, 14, TXT);
        if (button({x + 100, y + 4, 84, 32}, out.wantArmed[L] ? "disarm" : "arm", out.wantArmed[L], RED)) { if (out.wantArmed[L]) out.disarm(L); else out.arm(L); }
        if (button({x + 6, y + 40, Q - 12, 30}, c.inService ? out.dacName(L) : "Marked offline", false, BLUE)) { out.selLaser = L; big = true; bigPage = PG_DACS; }
        field(L, {x + 6, y + 76, 178, 178}, 22);
        if (button({x + 6, y + 260, 86, 34}, "Edit zones", false, BLUE)) { out.selLaser = L; out.selZone = -1; big = true; bigPage = PG_ZONES; }
        if (button({x + 98, y + 260, 86, 34}, ok ? "Confirmed" : "Confirm", ok, GREEN)) out.confirmZones(L);
        text("Power limit", x + 8, y + 312, 10, DIM); text(ofToString(c.power * 100, 0) + "%", x + Q - 8, y + 312, 10, TXT, 2); slider("pw" + ofToString(L), {x + 6, y + 317, Q - 12, 32}, c.power, AMBER, false, true);
        const float fps = l->hasDac() ? l->getFrameRate() : 0; const int pts = (int)out.live[L].size(); text(l->hasDac() && pts > 1 ? ofToString(out.kpps(L)) + "k, " + ofToString(pts) + " pts, " + ofToString(fps, 0) + " Hz" + (fps < 18 ? " flicker" : "") : "", x + 8, y + 368, 10, fps < 18 ? AMBER : DIM);
        std::string w = out.whyNot(L); text(out.wantArmed[L] ? "Armed" : w.empty() ? "Ready to arm" : w, x + 8, y + 386, 10, out.wantArmed[L] ? RED : w.empty() ? GREEN : DIM);
        if (L == 0 && button({x + 6, y + 408, Q - 12, 36}, "Assign controllers", false, BLUE)) out.autoAssign();
        if (L == 3) { text("Line-up brightness", x + 8, y + 405, 10, DIM); float lv = out.lineupLevel / .4f; if (slider("lv", {x + 6, y + 412, Q - 12, 32}, lv, GREEN, false, true)) out.lineupLevel = lv * .4f; }
    }
}

ofRectangle ofApp::roomRect() const { return big ? ofRectangle(806, 112, 784, 290) : VIEW; }

// Setup: controllers, placement, zones, galvos.
void ofApp::setupPages() {
    const char* n[] = {"Controllers", "Placement", "Zones", "Galvo tuning"}; for (int i = 0; i < 4; i++) if (button({806.f + i * 146, 66, 140, 40}, n[i], bigPage == i, BLUE)) bigPage = i;
    if (button({1440, 66, 150, 40}, "Done", true, BLUE, 14)) big = false;
    if (bigPage == PG_DACS) pageDacs(); else if (bigPage == PG_PLACE) pagePlace(); else if (bigPage == PG_ZONES) pageZones(); else pageGalvo();
}
void ofApp::laserPicker(float x, float y, float w) { for (int i = 0; i < LASERS; i++) if (button({x + i * w, y, w - 6, 38}, "Laser " + ofToString(i + 1), i == out.selLaser, BLUE)) { out.selLaser = i; out.selZone = -1; } }

void ofApp::pageDacs() {
    ofSetColor(PANEL); ofDrawRectRounded(806, 410, 784, 482, 4); auto list = out.dacs(); float y = 420;
    text("Ether Dreams on the network", 818, y + 16, 14, TXT); text("Goes to laser", 1180, y + 16, 12, DIM); if (button({1430, y - 4, 150, 32}, "Assign free ones", false, BLUE)) out.autoAssign(); y += 36;
    if (list.empty()) text("None found yet. Check power and network cables. They appear here by themselves.", 818, y + 24, 12, AMBER);
    for (size_t i = 0; i < list.size() && i < 5; i++) {
        auto& d = list[i]; const bool ok = d.online && !(d.laser >= 0 && !out.dacGood(d.laser)); ofSetColor(ok ? GREEN : RED); ofDrawCircle(826, y + 19, 6); text(d.name, 842, y + 17, 12, TXT, 0, 210); text(ok ? (d.busy && d.laser < 0 && !out.justReleased(d.label) ? "In use by another program" : "Online") : "Not responding", 842, y + 33, 10, ok ? DIM : RED);
        for (int L = 0; L < LASERS; L++) if (button({1060.f + L * 74, y, 68, 38}, ofToString(L + 1), d.laser == L, GREEN, 14)) out.assign(d.label, d.laser == L ? -1 : L);
        if (d.laser >= 0) text("tap again to remove", 1366, y + 23, 10, DIM); y += 44;
    }
    y = 686; ofSetColor(LINE); ofDrawRectangle(818, y - 6, 760, 1); text("Lasers", 818, y + 14, 14, TXT); text("Mark a broken or absent projector offline. It cannot be armed, and clips close up the gap.", 890, y + 14, 12, DIM); y += 26;
    for (int L = 0; L < LASERS; L++) {
        const float x = 814 + L * 194; auto& c = out.cfg[L]; std::string w = out.whyNot(L); ofSetColor(BG); ofDrawRectRounded(x, y, 186, 168, 4); text("Laser " + ofToString(L + 1), x + 10, y + 22, 14, TXT); text(out.getLaser(L)->hasDac() ? out.dacName(L) : "no controller", x + 10, y + 42, 10, DIM, 0, 168);
        if (button({x + 8, y + 54, 82, 40}, "Working", c.inService, GREEN)) out.setService(L, true); if (button({x + 96, y + 54, 82, 40}, "Offline", !c.inService, RED)) out.setService(L, false);
        text(!c.inService ? "Left out of the show" : out.wantArmed[L] ? "Armed" : w.empty() ? "Ready to arm" : w, x + 10, y + 116, 10, !c.inService ? RED : w.empty() ? GREEN : AMBER, 0, 168); text(ofToString(out.zoneCount(L)) + (out.zoneCount(L) == 1 ? " zone, " : " zones, ") + ofToString(out.kpps(L)) + " kpps", x + 10, y + 136, 10, DIM);
    }
}

void ofApp::pagePlace() {
    ofSetColor(PANEL); ofDrawRectRounded(806, 410, 784, 482, 4); const ofRectangle m(814, 418, 460, 466); const float K = 27, ox = m.getCenter().x, oz = m.y + 118; ofSetColor(8, 9, 12); ofDrawRectangle(m);
    ofSetColor(26, 28, 34); for (int i = -8; i <= 8; i++) ofDrawRectangle(ox + i * K, m.y, 1, m.height); for (int i = -4; i <= 12; i++) ofDrawRectangle(m.x, oz + i * K, m.width, 1); text("back of stage", m.x + 8, m.y + 16, 10, DIM); text("audience, seen from above. 1 square = 1 metre", m.x + 8, m.getBottom() - 8, 10, DIM);
    for (int L = 0; L < LASERS; L++) {
        auto& c = out.cfg[L]; const float x = ox + c.px * K, y = oz + c.pz * K, a = ofDegToRad(c.aim), h = ofDegToRad(c.scan / 2), R = 92; const bool sel = L == out.selLaser; const ofColor col = !c.inService ? ofColor(110, 50, 50) : sel ? BLUE : DIM;
        auto at = [&](float q, float r) { return glm::vec2(x + sinf(a + q) * r, y + cosf(a + q) * r); }; ofMesh w; w.setMode(OF_PRIMITIVE_TRIANGLE_FAN); w.addVertex({x, y, 0}); for (int i = 0; i <= 12; i++) { auto p = at(-h + 2 * h * i / 12, R * 1.5f); w.addVertex({p.x, p.y, 0}); } ofSetColor(col, sel ? 46 : 22); w.draw();
        const glm::vec2 e = at(0, R); ofSetColor(col); ofSetLineWidth(2 * S); ofDrawLine(x, y, e.x, e.y); ofSetLineWidth(1); ofDrawCircle(e.x, e.y, 9); ofDrawCircle(x, y, 15); text(ofToString(L + 1), x, y + 5, 14, ofColor(12), 1);
        const std::string mv = "pm" + ofToString(L), ai = "pa" + ofToString(L); if (Ptr* p = hit({x - 22, y - 22, 44, 44})) { p->hot = mv; out.selLaser = L; } if (Ptr* p = hit({e.x - 20, e.y - 20, 40, 40})) { p->hot = ai; out.selLaser = L; }
        if (Ptr* p = held(mv)) { c.px = ofClamp((p->x - ox) / K, -8, 8); c.pz = ofClamp((p->y - oz) / K, -4, 12); } if (Ptr* p = held(ai)) if (std::hypot(p->x - x, p->y - y) > 12) { c.aim = ofRadToDeg(atan2f(p->x - x, p->y - y)); if (std::fabs(c.aim) < 2) c.aim = 0; }
    }
    auto& c = out.cfg[out.selLaser]; laserPicker(1284, 418, 76); float y = 466;
    auto row = [&](const std::string& n, float& v, float lo, float hi, const std::string& u) { text(n, 1286, y + 13, 12, TXT); text(ofToString(v, u == " m" ? 1 : 0) + u, 1580, y + 13, 12, DIM, 2); float t = (v - lo) / (hi - lo); if (slider("pl" + n, {1284, y + 19, 298, 28}, t, BLUE)) v = lo + t * (hi - lo); y += 55; };
    row("Height", c.py, 0, 8, " m"); row("Aim left-right", c.aim, -180, 180, " deg"); row("Tilt up", c.tilt, -60, 90, " deg"); row("Full scan angle", c.scan, 10, 80, " deg");
    if (button({1284, y + 4, 146, 38}, "Hung upside down", c.hung, GREEN)) c.hung = !c.hung; if (button({1436, y + 4, 146, 38}, "Swap left-right", c.swap, GREEN)) c.swap = !c.swap; y += 62;
    for (auto& t : {"Drag a numbered circle to move a laser, and", "the small dot to aim it. This changes only the", "preview, never the real beams.", "Measure the scan angle: project the zone border", "and compare its width to the distance."}) { text(t, 1286, y, 12, DIM); y += 19; }
}

void ofApp::pageZones() {
    ofSetColor(PANEL); ofDrawRectRounded(806, 112, 784, 780, 4); const int L = out.selLaser; auto& zs = out.cfg[L].guard.zones; const float x = 1444, w = 138; laserPicker(814, 118, 156);
    field(L, {814, 164, 622, 622}, 36);
    float y = 118; const bool has = out.selZone >= 0 && out.selZone < (int)zs.size(); auto B = [&](const std::string& n, bool on, ofColor c, float h = 42) { bool b = button({x, y, w, h}, n, on, c); y += h + 6; return b; };
    if (B("+ Projection zone", false, GREEN)) { if (out.zoneCount(L) >= 4) out.say("Four projection zones per laser is the limit"); else { zs.push_back({false, 250, 250, 300, 300}); out.selZone = (int)zs.size() - 1; out.zonesChanged(L); } }
    if (B("+ Danger zone", false, RED)) { zs.push_back({true, 250, 500, 300, 200}); out.selZone = (int)zs.size() - 1; out.zonesChanged(L); }
    if (B("Delete zone", false, RED) && has) { if (!zs[out.selZone].danger && out.zoneCount(L) == 1) out.say("Each laser needs at least one projection zone"); else { zs.erase(zs.begin() + out.selZone); out.selZone = -1; out.zonesChanged(L); return; } }
    y += 6; text(has ? "Nudge" : "Tap a zone", x, y + 10, 12, DIM); y += 18; static bool resize = false; if (button({x, y, 66, 40}, "Move", !resize, BLUE)) resize = false; if (button({x + 72, y, 66, 40}, "Size", resize, BLUE)) resize = true; y += 46;
    const char* ar[] = {"<", ">", "up", "dn"}; for (int i = 0; i < 4; i++) if (button({x + (i % 2) * 72, y + (i / 2) * 50, 66, 44}, ar[i], false, BLUE, 14) && has) { auto& q = zs[out.selZone]; const float dx = i == 0 ? -4 : i == 1 ? 4 : 0, dy = i == 2 ? -4 : i == 3 ? 4 : 0; if (resize) { q.w = ofClamp(q.w + dx, 30, 800 - q.x); q.h = ofClamp(q.h + dy, 30, 800 - q.y); } else { q.x = ofClamp(q.x + dx, 0, 800 - q.w); q.y = ofClamp(q.y + dy, 0, 800 - q.h); } out.zonesChanged(L); } y += 112;
    const bool pic = has && !zs[out.selZone].danger; text(pic ? "Picture in this zone" : "", x, y + 6, 12, DIM); y += 14;
    if (pic) { auto& q = zs[out.selZone]; if (B("Flip left-right", q.flipX, GREEN, 36)) q.flipX = !q.flipX; if (B("Flip up-down", q.flipY, GREEN, 36)) q.flipY = !q.flipY; if (B("Turned " + ofToString(q.turn * 90) + " deg", q.turn != 0, GREEN, 36)) q.turn = (q.turn + 1) % 4; } else y += 126;
    y += 4; if (B("LINE-UP", out.lineup, GREEN)) out.setLineup(!out.lineup);
    if (B(out.wantArmed[L] ? "Disarm laser " + ofToString(L + 1) : "Arm laser " + ofToString(L + 1), out.wantArmed[L], RED)) { if (out.wantArmed[L]) out.disarm(L); else out.arm(L); }
    const bool ok = out.zonesOk(L); if (B(ok ? "Confirmed" : "Confirm zones", ok, GREEN)) out.confirmZones(L);
    text("Clips play inside the green zones. Light never leaves them, and never enters red.", 818, 806, 12, DIM); text("Turn on LINE-UP and arm this laser to see the real edges and its number. Check by eye, then confirm.", 818, 826, 12, DIM);
    text("Line-up brightness", 818, 866, 12, DIM); float lv = out.lineupLevel / .4f; if (slider("lv2", {960, 846, 300, 32}, lv, GREEN, false, true)) out.lineupLevel = lv * .4f;
    std::string wn = out.whyNot(L); if (!out.wantArmed[L] && !wn.empty()) text(wn, 1280, 866, 12, AMBER);
}

void ofApp::pageGalvo() {
    ofSetColor(PANEL); ofDrawRectRounded(806, 410, 784, 482, 4); const int L = out.selLaser; auto l = out.getLaser(L); auto& c = out.cfg[L]; int k = out.kpps(L); laserPicker(814, 416, 124);
    const ofColor kc = k > c.rated ? RED : k > c.rated - 5 ? AMBER : GREEN; text("Galvo speed", 818, 482, 14, TXT); text(ofToString(k) + " kpps", 1306, 484, 24, kc, 2);
    float t = (k - 12) / 48.f; const ofRectangle sr(870, 494, 384, 40); if (button({814, 494, 50, 40}, "-", false, BLUE, 14)) out.setKpps(L, k - 1); if (slider("kpps", sr, t, kc)) out.setKpps(L, 12 + (int)std::lround(t * 48)); if (button({1260, 494, 50, 40}, "+", false, BLUE, 14)) out.setKpps(L, k + 1);
    { const float rx = sr.x + sr.width * (c.rated - 12) / 48.f; ofSetColor(TXT); ofDrawRectangle(rx - 1, sr.y - 5, 2, sr.height + 10); }
    const int pre[] = {12, 20, 30, 40, 50, 60}; for (int i = 0; i < 6; i++) if (button({814.f + i * 83, 542, 79, 32}, ofToString(pre[i]) + "k", k == pre[i], BLUE)) out.setKpps(L, pre[i]);
    text("Rated for " + ofToString(c.rated) + " kpps", 818, 602, 12, TXT); if (button({964, 584, 40, 28}, "-", false, BLUE)) c.rated = std::max(12, c.rated - 1); if (button({1008, 584, 40, 28}, "+", false, BLUE)) c.rated = std::min(60, c.rated + 1); text(k > c.rated ? "Above rating: can damage the galvos" : "Ratings assume a small, 8 degree picture", 1060, 602, 10, k > c.rated ? RED : DIM);
    float ss = l->scannerSync / 12.f; text("Colour delay", 818, 640, 12, TXT); if (slider("sync", {920, 622, 330, 30}, ss, BLUE, false, true)) l->scannerSync = ss * 12; text(ofToString(l->scannerSync.get(), 1), 1262, 640, 12, DIM);
    text("Test pattern", 818, 676, 14, TXT); if (button({1200, 660, 110, 26}, "Pattern off", out.pattern < 0, ofColor(150, 156, 168), 10)) out.pattern = -1;
    for (int i = 0; i < PT_COUNT; i++) if (button({814.f + (i % 4) * 125, 692.f + (i / 4) * 40, 121, 36}, patternName(i), out.pattern == i, GREEN)) out.pattern = i;
    text(out.pattern >= 0 ? patternHelp(out.pattern) : "Pick a pattern, then arm this laser. The pattern stays inside its zones.", 818, 792, 12, out.pattern >= 0 ? TXT : DIM);
    text("Size", 818, 826, 12, TXT); slider("ptsize", {876, 808, 168, 30}, out.patternSize, BLUE); text("Light", 1058, 826, 12, TXT); float lv = out.patternLevel / .4f; if (slider("ptlev", {1102, 808, 208, 30}, lv, AMBER, false, true)) out.patternLevel = lv * .4f;
    text("Start small and slow. Raise the speed until the picture breaks up, then back off 10%.", 818, 866, 12, DIM);
    field(L, {1326, 418, 256, 256}, 22); if (button({1326, 684, 256, 44}, out.wantArmed[L] ? "Disarm laser " + ofToString(L + 1) : "Arm laser " + ofToString(L + 1), out.wantArmed[L], RED, 14)) { if (out.wantArmed[L]) out.disarm(L); else out.arm(L); }
    std::string wn = out.whyNot(L); text(out.wantArmed[L] ? "Armed" : wn.empty() ? "Ready to arm" : wn, 1330, 748, 12, out.wantArmed[L] ? RED : wn.empty() ? GREEN : AMBER); const int n = (int)out.live[L].size(); if (n > 1) text(ofToString(n) + " points = " + ofToString(k * 1000 / n) + " Hz", 1330, 826, 12, DIM);
    if (button({1326, 846, 256, 36}, "Colour balance and more", false, BLUE)) { setupMode = true; out.setGuiVisible(true); out.selectAndShowLaser(L); }
}

void ofApp::fxPanel() {
    const float x = SIDE.x, y = SIDE.y; ofSetColor(PANEL); ofDrawRectRounded(SIDE, 4);
    for (int i = 0; i < BANK; i++) { const ofRectangle r(x + 8 + (i % 8) * 96.f, y + 7 + (i / 8) * 35.f, 92, 32); int on = -1; for (int k = 0; k < SLOTS; k++) if (show.slot[k] == i) on = k; if (button(r, show.bank[i].name, editFx == i, BLUE)) editFx = i; if (on >= 0) { ofSetColor(AMBER); ofDrawRectRounded(r.x + 2, r.y + 2, 15, 14, 3); text(ofToString(on + 1), r.x + 9.5f, r.y + 13, 10, ofColor(12), 1); } }
    FxDef& f = show.bank[editFx]; const FxInfo& in = fxInfo(f.type); float yy = y + 184; ofSetColor(LINE); ofDrawRectangle(x + 8, yy - 5, 768, 1);
    text(f.name, x + 14, yy + 24, 24, TXT); text(in.help, x + 190, yy + 21, 12, DIM);
    if (button({x + 520, yy + 2, 40, 32}, "<", false, BLUE, 14)) { const int t = (f.type + FX_TYPES - 1) % FX_TYPES; f.type = t; f.name = fxInfo(t).name; touch(); } text(fxInfo(f.type).name, x + 610, yy + 23, 12, TXT, 1); if (button({x + 660, yy + 2, 40, 32}, ">", false, BLUE, 14)) { const int t = (f.type + 1) % FX_TYPES; f.type = t; f.name = fxInfo(t).name; touch(); } if (button({x + 706, yy + 2, 70, 32}, "Reset", false, BLUE)) { f = factoryFx()[editFx]; touch(); }
    yy += 42; text("Speed", x + 14, yy + 21, 12, in.rate ? TXT : LINE); if (in.rate) for (int i = 0; i < 7; i++) if (button({x + 100 + i * 82.f, yy, 78, 32}, fxRateName(i), fxRateIndex(f.rate) == i, BLUE, 10)) { f.rate = fxRates()[i]; touch(); } if (in.rate && button({x + 676, yy, 100, 32}, "Reverse", f.reverse, GREEN)) { f.reverse = !f.reverse; touch(); }
    auto row = [&](const std::string& n, float& v, const std::string& val, bool use) { text(n, x + 14, yy + 20, 12, use ? TXT : LINE); if (!use) { yy += 38; return false; } bool ch = slider("fxp" + n, {x + 100, yy, 500, 31}, v, AMBER); text(val, x + 612, yy + 20, 12, DIM); if (ch) touch(); yy += 38; return ch; };
    yy += 40; row("Strength", f.depth, ofToString(f.depth * 100, 0) + "% at full fader", true); row("Zone delay", f.offset, f.offset < .01f ? "all together" : ofToString(f.offset, 2) + " cycle per zone", in.rate); float de = std::sqrt((f.detail - .25f) / 7.75f); if (row("Detail", de, ofToString(f.detail, 1) + " across", in.detail)) f.detail = .25f + de * de * 7.75f;
    text("Put on fader", x + 14, yy + 26, 12, TXT); for (int i = 0; i < SLOTS; i++) if (button({x + 100 + i * 84.f, yy + 2, 80, 40}, ofToString(i + 1), show.slot[i] == editFx, AMBER, 14)) { show.slot[i] = editFx; touch(); }
    text(show.lock ? "Speeds follow the tempo. Tap TAP or the APC40's Tap Tempo on the beat." : "Tempo lock is off, so clips and FX run at their own steady speed.", x + 14, y + 442, 10, DIM);
}

void ofApp::clipPanel() {
    const float x = SIDE.x, y = SIDE.y; ofSetColor(PANEL); ofDrawRectRounded(SIDE, 4); Clip& c = show.clips[editClip];
    if (typing) { keyboard(); return; }
    if (button({x + 8, y + 8, 100, 34}, show.playing(editClip) ? "Stop" : "Play", show.playing(editClip), GREEN) && c.used) show.press(editClip);
    if (c.used && button({x + 114, y + 8, 230, 34}, c.name + "  (rename)", false, BLUE)) typing = true;
    if (button({x + 508, y + 8, 84, 34}, "Copy", false, BLUE) && c.used) clipboard = c;
    if (button({x + 598, y + 8, 84, 34}, "Paste", false, BLUE) && clipboard.used) { c = clipboard; touch(); }
    if (button({x + 688, y + 8, 88, 34}, "Clear", false, RED)) { show.pads[editClip] = PadState(); c = Clip(); touch(); }
    if (!c.used) { text("Empty pad: page " + ofToString(editClip / 40 + 1) + ", row " + ofToString(editClip % 40 / 8 + 1) + ", column " + ofToString(editClip % 8 + 1), x + 392, y + 170, 14, TXT, 1); if (button({x + 200, y + 200, 180, 48}, "Make a clip here", true, BLUE)) { c = mk("New clip", G_FAN, 5, .8f, .4f, C_SOLID, .33f); touch(); } if (button({x + 400, y + 200, 180, 48}, "Use an ILDA file", true, BLUE)) { tab = 3; lib.rescan(); } return; }
    float yy = y + 50;
    if (c.ilda()) { text(c.anim && c.anim->ok() ? c.file + ": " + ofToString(c.anim->frames.size()) + " frames, up to " + ofToString(c.anim->points) + " points" : c.anim ? c.file + ": " + c.anim->error : "loading", x + 14, yy + 16, 12, DIM, 0, 500); yy += 32; }
    else { for (int g = 0; g < G_COUNT; g++) if (button({x + 8 + (g % 8) * 96.f, yy + (g / 8) * 33.f, 92, 29}, genName(g, c.speed > 0), c.gen == g, BLUE, 10)) { c.gen = g; touch(); } yy += 102; }
    auto row = [&](const std::string& n, float& v, const std::string& val, ofColor k) { text(n, x + 12, yy + 19, 12, TXT); bool ch = slider("ed" + n, {x + 96, yy, 300, 29}, v, k); text(val, x + 404, yy + 19, 12, DIM); if (ch) touch(); yy += 33; return ch; };
    if (!c.ilda()) { float n = (c.count - 1) / 11.f; if (row("Count", n, ofToString(c.count), BLUE)) c.count = 1 + (int)std::lround(n * 11); }
    row("Size", c.size, ofToString(c.size * 100, 0) + "%", BLUE); if (c.ilda()) row("Speed", c.amount, c.speed > 0 ? "follows the beat" : ofToString(c.fps(), 0) + " fps", BLUE); else if (usesShape(c) || c.speed > 0) row("Shape", c.amount, ofToString(c.amount * 100, 0) + "%", BLUE);
    static const float sp[] = {0, .03125f, .0625f, .125f, .25f, .5f, 1, 2}; static const char* spn[] = {"", "32 beats", "16 beats", "8 beats", "4 beats", "2 beats", "1 beat", "half beat"}; int si = 0; for (int i = 0; i < 8; i++) if (std::fabs(c.speed - sp[i]) < std::fabs(c.speed - sp[si])) si = i;
    float sv = si / 7.f; if (row(c.ilda() ? "Cycle" : "Movement", sv, si == 0 ? (c.ilda() ? "own speed" : "still") : c.ilda() ? spn[si] : std::string("loops in ") + spn[si], BLUE)) c.speed = sp[(int)std::lround(sv * 7)];
    row("Colour A", c.hueA, "", ofColor::fromHsb(ofClamp(c.hueA, 0, 1) * 255, 255, 255)); row("Colour B", c.hueB, "", ofColor::fromHsb(ofClamp(c.hueB, 0, 1) * 255, 255, 255)); row("Saturation", c.sat, ofToString(c.sat * 100, 0) + "%", BLUE);
    for (int i = 0; i < C_COUNT; i++) if (button({x + 96 + i * 82.f, yy, 78, 29}, i == 0 && c.ilda() ? "From file" : colName(i, !c.ilda() && c.moves()), c.colMode == i, BLUE, 10)) { c.colMode = i; touch(); } text("Colours", x + 12, yy + 19, 12, TXT); yy += 33;
    text("Zones", x + 12, yy + 19, 12, TXT); { auto zl = out.zoneList(true); const float w = std::min(60.f, 438.f / std::max<size_t>(1, zl.size())); for (size_t i = 0; i < zl.size(); i++) if (button({x + 96 + i * w, yy, w - 4, 29}, Output::zoneName(zl[i]), c.zones >> zl[i].bit & 1, GREEN, 10)) { c.zones ^= 1 << zl[i].bit; touch(); } }
    if (button({x + 548, yy, 110, 29}, "In each zone", !c.span, GREEN)) { c.span = false; touch(); } if (button({x + 664, yy, 112, 29}, "Across zones", c.span, GREEN)) { c.span = true; touch(); }
    ofRectangle pv(x + 548, y + (c.ilda() ? 84 : 152), 228, 200); ofSetColor(8, 9, 12); ofDrawRectangle(pv); ofSetLineWidth(2 * S);      // preview, never sent to a laser
    drawFrame(generate(c, !c.ilda() ? 0 : show.playing(editClip) ? show.pads[editClip].phase : (float)std::fmod(ofGetElapsedTimef() * c.cyclesPerSecond(show.bpm), 1024.0)), pv.getCenter().x, pv.getCenter().y, 94, 94, 1); ofSetLineWidth(1);
}

void ofApp::keyboard() {
    const float x = SIDE.x + 12, y = SIDE.y; std::string& n = show.clips[editClip].name; text(n + (fmodf(ofGetElapsedTimef(), 1) < .5f ? "|" : ""), x + 8, y + 40, 24, TXT);
    const char* rows[] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM_.+"}; for (int r = 0; r < 4; r++) for (int i = 0; i < 10; i++) { std::string k(1, rows[r][i]); if (button({x + i * 76.f, y + 66 + r * 72.f, 70, 66}, k, false, BLUE, 14) && n.size() < 16) { n += n.empty() || n.back() == ' ' ? k : ofToLower(k); touch(); } }
    if (button({x, y + 354, 450, 60}, "space", false, BLUE, 14) && n.size() < 16) { n += ' '; touch(); } if (button({x + 456, y + 354, 146, 60}, "delete", false, AMBER, 14) && !n.empty()) { n.pop_back(); touch(); } if (button({x + 608, y + 354, 146, 60}, "Done", true, GREEN, 14)) typing = false;
}

void ofApp::filePanel() {
    const float x = SIDE.x, y = SIDE.y; ofSetColor(PANEL); ofDrawRectRounded(SIDE, 4); auto items = lib.items(); const int per = 24, pages = std::max(1, ((int)items.size() + per - 1) / per); int pg = (int)ofClamp(fileScroll, 0, pages - 1);
    const Clip& t = show.clips[editClip]; text("Tap a file to put it on the outlined pad" + std::string(t.used ? " (replaces " + t.name + ")" : ""), x + 12, y + 28, 12, TXT, 0, 440);
    if (button({x + 458, y + 8, 96, 34}, "Refresh", false, BLUE)) lib.rescan();
    if (button({x + 560, y + 8, 216, 34}, "Add this page to free pads", false, BLUE)) for (int i = pg * per; i < std::min((int)items.size(), (pg + 1) * per); i++) addFile(items[i], nextFree(editClip));
    if (items.empty()) { text("No .ild files found", x + 392, y + 190, 14, TXT, 1); text("Plug in a USB stick with .ild files and tap Refresh, or copy files into bin/data/ilda", x + 392, y + 216, 12, DIM, 1); return; }
    for (int i = 0; i < per && pg * per + i < (int)items.size(); i++) { auto& it = items[pg * per + i]; if (button({x + 8 + (i % 3) * 257.f, y + 50 + (i / 3) * 44.f, 252, 39}, (it.removable ? "USB: " : "") + it.label, false, BLUE)) { addFile(it, editClip); int k = nextFree(editClip); if (k >= 0) { editClip = k; show.page = k / 40; } } }
    if (button({x + 8, y + 408, 120, 36}, "< Back", false, BLUE)) fileScroll = std::max(0, pg - 1); text("Page " + ofToString(pg + 1) + " of " + ofToString(pages) + ", " + ofToString(items.size()) + " files", x + 392, y + 431, 12, DIM, 1); if (button({x + 656, y + 408, 120, 36}, "Next >", false, BLUE)) fileScroll = std::min(pages - 1, pg + 1);
}

// ---------------------------------------------------------------- input
void ofApp::keyPressed(int k) {
    if (k == OF_KEY_ESC) { out.disarmAll(); out.say("Disarmed"); typing = false; return; }      // always first
    if (k == OF_KEY_TAB) { setupMode = !setupMode; typing = false; out.setGuiVisible(setupMode); if (setupMode) out.selectAndShowLaser(out.selLaser); else out.neutralAll(); return; }
    if (k == OF_KEY_F11) { ofToggleFullscreen(); return; }
    if (setupMode) return;
    if (typing) { auto& n = show.clips[editClip].name; if (k == OF_KEY_RETURN) typing = false; else if (k == OF_KEY_BACKSPACE || k == OF_KEY_DEL) { if (!n.empty()) n.pop_back(); } else if (k >= 32 && k < 127 && n.size() < 16) n += (char)k; touch(); return; }
    if (k == ' ') { show.blackout = !show.blackout; return; } if (k == OF_KEY_RETURN) { show.tap(ofGetElapsedTimef()); return; }
    if (k == OF_KEY_UP) { show.page = std::max(0, show.page - 1); return; } if (k == OF_KEY_DOWN) { show.page = std::min(PAGES - 1, show.page + 1); return; }
    if (k > 0 && k < 128) if (const char* p = strchr(PADKEYS, ofToLower(std::string(1, (char)k))[0])) { if (keyPad.count(k)) return; int i = show.page * 40 + (int)(p - PADKEYS); keyPad[k] = i; show.press(i); }
}
void ofApp::keyReleased(int k) { auto i = keyPad.find(k); if (i != keyPad.end()) { show.release(i->second); keyPad.erase(i); } }
void ofApp::mouseMoved(int x, int y) { hx = x / S; hy = y / S; }
void ofApp::mouseDragged(int x, int y, int) { hx = x / S; hy = y / S; pMove(-1, x, y); }
void ofApp::mousePressed(int x, int y, int b) { if (setupMode && y < ofGetHeight() - 56 * S) return; if (b == 0 || b == 2) pDown(-1, x, y, b == 2); }
void ofApp::mouseReleased(int, int, int) { pUp(-1); }
void ofApp::mouseScrolled(int, int, float, float sy) { if (!setupMode && !big && VIEW.inside(hx, hy)) dist = ofClamp(dist - sy * .6f, 5, 30); if (tab == 3 && SIDE.inside(hx, hy)) fileScroll = std::max(0.f, fileScroll - sy); }
void ofApp::dragEvent(ofDragInfo d) { std::vector<std::string> v; for (auto& f : d.files) { std::string p = std::filesystem::path(f).string(); if (v.size() < PAGES * 40) { v.push_back(p); int k = nextFree(tab == 1 || tab == 3 ? editClip : show.page * 40); if (k < 0) break; assignTo[ofFilePath::getFileName(p)] = k; } } lib.import(v); }
