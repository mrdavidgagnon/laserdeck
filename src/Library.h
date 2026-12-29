// ILDA files on disk. All reading happens on a worker thread, because a big file
// can take longer than the output watchdog allows.
#pragma once
#include "Ilda.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <thread>

namespace deck {
class Library {
public:
    struct Item { std::string path, label; bool removable = false; };
    std::string dir;                                     // data/ilda
    ~Library() { stop(); }

    void start(const std::string& d) { dir = d; std::error_code e; std::filesystem::create_directories(dir, e); run = true; th = std::thread([this] { work(); }); rescan(); }
    void stop() { { std::lock_guard<std::mutex> l(m); run = false; } cv.notify_all(); if (th.joinable()) th.join(); }

    std::shared_ptr<const IldaAnim> get(const std::string& file) {   // null while loading
        std::lock_guard<std::mutex> l(m); auto i = cache.find(file); if (i != cache.end()) return i->second;
        cache[file] = nullptr; jobs.push_back([this, file] { auto a = loadIlda(dir + "/" + file, file); std::lock_guard<std::mutex> k(m); cache[file] = a; }); cv.notify_one(); return nullptr;
    }
    // Copies files in (if needed) and loads them. done(name) is delivered by poll(), on the caller's thread.
    void import(const std::vector<std::string>& paths) {
        std::lock_guard<std::mutex> l(m);
        for (auto& p : paths) { pending++; jobs.push_back([this, p] { importOne(p); pending--; }); }
        cv.notify_one();
    }
    void rescan() { std::lock_guard<std::mutex> l(m); jobs.push_back([this] { scan(); }); cv.notify_one(); }
    std::vector<Item> items() { std::lock_guard<std::mutex> l(m); return found; }
    int busy() const { return pending; }
    struct Result { std::string file, error; };
    std::vector<Result> poll() { std::lock_guard<std::mutex> l(m); auto r = std::move(results); results.clear(); return r; }

    static std::string lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
    static std::string whyNot(const std::string& path) {         // formats people will try that cannot be opened
        const std::string e = lower(std::filesystem::path(path).extension().string());
        if (e == ".ild" || e == ".ilda") return "";
        if (e == ".cpdk" || e == ".tmln") return "Liberation decks only open in Liberation";
        if (e == ".lds" || e == ".qs" || e == ".beyond" || e == ".pfs" || e == ".beyw" || e == ".qshow" || e == ".fb4") return "Pangolin files are closed. Open it in LD2000 and export .ild";
        return "Only .ild files can be imported";
    }

private:
    std::mutex m; std::condition_variable cv; std::thread th; bool run = false; std::deque<std::function<void()>> jobs; std::atomic<int> pending{0};
    std::map<std::string, std::shared_ptr<const IldaAnim>> cache; std::vector<Item> found; std::vector<Result> results;

    void work() { for (;;) { std::function<void()> j; { std::unique_lock<std::mutex> l(m); cv.wait(l, [this] { return !run || !jobs.empty(); }); if (!run) return; j = std::move(jobs.front()); jobs.pop_front(); } try { j(); } catch (std::exception&) {} } }
    void importOne(const std::string& p) {
        namespace fs = std::filesystem; Result r; r.file = fs::path(p).filename().string(); r.error = whyNot(p);
        if (r.error.empty()) {
            auto a = loadIlda(p, r.file); std::error_code e;
            if (!a->ok()) r.error = a->error;
            else {
                fs::path to = fs::path(dir) / r.file;
                if (!fs::equivalent(p, to, e)) {       // same name, different file: keep both
                    for (int n = 2; fs::exists(to, e) && fs::file_size(to, e) != fs::file_size(p, e); n++) to = fs::path(dir) / (fs::path(p).stem().string() + " " + std::to_string(n) + fs::path(p).extension().string());
                    e.clear(); fs::copy_file(p, to, fs::copy_options::overwrite_existing, e); if (e) r.error = "could not copy it: " + e.message();
                }
                r.file = to.filename().string(); std::lock_guard<std::mutex> l(m); cache[r.file] = a;
            }
        }
        { std::lock_guard<std::mutex> l(m); results.push_back(r); }
    }
    void scan() {
        namespace fs = std::filesystem; std::vector<Item> v; std::error_code e;
        auto walk = [&](const fs::path& root, bool rem) { int depth = 6; for (fs::recursive_directory_iterator i(root, fs::directory_options::skip_permission_denied, e), end; !e && i != end && v.size() < 5000; i.increment(e)) { if (i.depth() > depth) { i.disable_recursion_pending(); continue; } const std::string x = lower(i->path().extension().string()), n = i->path().filename().string(); if ((x == ".ild" || x == ".ilda") && n[0] != '.') v.push_back({i->path().string(), n, rem}); } };
        walk(dir, false);
        for (const char* r : {"/media", "/run/media"}) if (fs::exists(r, e)) walk(r, true);
        std::sort(v.begin(), v.end(), [](const Item& a, const Item& b) { return a.removable != b.removable ? a.removable > b.removable : lower(a.label) < lower(b.label); });
        std::lock_guard<std::mutex> l(m); found = std::move(v);
    }
};
} // namespace deck
