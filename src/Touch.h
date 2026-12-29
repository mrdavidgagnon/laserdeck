// Real multi-touch on Linux, read straight from the touchscreen (evdev), so ten
// fingers work whatever the desktop does. Used while the app is full screen; in
// a window, or without permission, touches arrive as an ordinary mouse.
#pragma once
#include <functional>
#include <string>
#if defined(__linux__) && !defined(LASERDECK_NO_EVDEV)
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

class TouchInput {
public:
    enum What { DOWN, MOVE, UP };
    std::string status = "no touchscreen";
    int rotation = 0;                                   // 0, 90, 180 or 270, if the picture is turned but the glass is not
    std::function<void(What, int id, float x, float y)> on = [](What, int, float, float) {};   // x, y in 0..1
    bool active() const { return fd >= 0; }
    ~TouchInput() { close(); }

    void update(double now, bool want) {
        if (!want) { close(); return; }
        if (fd < 0) { if (now - last < 2) return; last = now; open(); if (fd < 0) return; }
        input_event ev[64]; ssize_t n;
        while ((n = ::read(fd, ev, sizeof ev)) > 0) for (size_t i = 0; i < n / sizeof(input_event); i++) event(ev[i]);
        if (n < 0 && errno != EAGAIN && errno != EINTR) close();        // unplugged
    }
    void close() { if (fd < 0) return; releaseAll(); ioctl(fd, EVIOCGRAB, 0); ::close(fd); fd = -1; status = "no touchscreen"; }

private:
    struct Slot { int id = -1, x = 0, y = 0; bool live = false, moved = false; } slot[16];
    int fd = -1, cur = 0; float x0 = 0, x1 = 1, y0 = 0, y1 = 1; double last = -10; bool dropped = false;

    void open() {
        if (const char* t = getenv("LASERDECK_TOUCH_TEST")) { fd = ::open(t, O_RDONLY | O_NONBLOCK); x0 = y0 = 0; x1 = y1 = 4095; if (fd >= 0) status = "touch test"; return; }
        DIR* d = opendir("/dev/input"); if (!d) return; bool denied = false;
        while (dirent* e = readdir(d)) {
            if (strncmp(e->d_name, "event", 5)) continue;
            int f = ::open((std::string("/dev/input/") + e->d_name).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC); if (f < 0) { denied |= errno == EACCES; continue; }
            unsigned char abs[ABS_MAX / 8 + 1] = {}, prop[INPUT_PROP_MAX / 8 + 1] = {}; ioctl(f, EVIOCGBIT(EV_ABS, sizeof abs), abs); ioctl(f, EVIOCGPROP(sizeof prop), prop);
            auto bit = [](unsigned char* b, int n) { return b[n / 8] >> (n % 8) & 1; };
            input_absinfo ax{}, ay{};
            if (bit(abs, ABS_MT_SLOT) && bit(abs, ABS_MT_POSITION_X) && bit(prop, INPUT_PROP_DIRECT) && !ioctl(f, EVIOCGABS(ABS_MT_POSITION_X), &ax) && !ioctl(f, EVIOCGABS(ABS_MT_POSITION_Y), &ay) && ax.maximum > ax.minimum && ay.maximum > ay.minimum) {
                x0 = ax.minimum; x1 = ax.maximum; y0 = ay.minimum; y1 = ay.maximum; char nm[128] = "touchscreen"; ioctl(f, EVIOCGNAME(sizeof nm - 1), nm);
                ioctl(f, EVIOCGRAB, 1); fd = f; cur = 0; dropped = false; for (auto& s : slot) s = Slot(); status = std::string("Touch: ") + nm; break;
            }
            ::close(f);
        }
        closedir(d); if (fd < 0) status = denied ? "Touch: no permission, run install-pi.sh" : "no touchscreen";
    }
    void event(const input_event& e) {
        if (e.type == EV_SYN && e.code == SYN_DROPPED) { dropped = true; releaseAll(); return; }     // events were lost: let go of everything
        if (dropped) { if (e.type == EV_SYN && e.code == SYN_REPORT) dropped = false; return; }
        if (e.type == EV_ABS) {
            if (e.code == ABS_MT_SLOT) cur = e.value;
            if (cur < 0 || cur >= 16) return;
            Slot& s = slot[cur];
            if (e.code == ABS_MT_TRACKING_ID) { if (s.live) { emit(UP, cur); s.live = false; } s.id = e.value; }
            else if (e.code == ABS_MT_POSITION_X) { s.x = e.value; s.moved = true; }
            else if (e.code == ABS_MT_POSITION_Y) { s.y = e.value; s.moved = true; }
        } else if (e.type == EV_SYN && e.code == SYN_REPORT)
            for (int i = 0; i < 16; i++) { Slot& s = slot[i]; if (s.id >= 0 && !s.live) { s.live = true; emit(DOWN, i); } else if (s.live && s.moved) emit(MOVE, i); s.moved = false; }
    }
    void emit(What w, int i) {
        float x = (slot[i].x - x0) / (x1 - x0), y = (slot[i].y - y0) / (y1 - y0), t;
        if (rotation == 90) { t = x; x = 1 - y; y = t; } else if (rotation == 180) { x = 1 - x; y = 1 - y; } else if (rotation == 270) { t = x; x = y; y = 1 - t; }
        on(w, i, x, y);
    }
    void releaseAll() { for (int i = 0; i < 16; i++) { if (slot[i].live) emit(UP, i); slot[i] = Slot(); } }
};
#else
class TouchInput { public: enum What { DOWN, MOVE, UP }; std::string status; int rotation = 0; std::function<void(What, int, float, float)> on; bool active() const { return false; } void update(double, bool) {} void close() {} };
#endif
