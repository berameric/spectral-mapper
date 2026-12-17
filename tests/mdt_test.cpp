// Talks to a fake MDT693B on a pseudo-terminal: connect, move, read the
// position back, then "pull the cable" and check that the program notices,
// releases the stage and reports it once. POSIX only (macOS / Linux).
#include <fcntl.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <util.h>
#else
#include <pty.h>
#endif

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Controller.h"
#include "Log.h"

using namespace std::chrono_literals;

// Minimal MDT693B: "x/y/zvoltage=V", "x/y/zvoltage?", "vlimit?", "id?". Every reply ends with ">".
class FakeMdt {
public:
    FakeMdt() {
        char name[128];
        if (openpty(&master_, &slave_, name, nullptr, nullptr) != 0) std::abort();
        port_ = name;
        fcntl(master_, F_SETFL, O_NONBLOCK);
        thread_ = std::thread([this] { run(); });
    }
    ~FakeMdt() {
        unplug();
        thread_.join();
        if (slave_ >= 0) close(slave_);
    }
    const std::string& port() const { return port_; }
    double volts(char axis) { return v_[axis - 'x']; }
    // Like turning the front-panel knob: the output changes without a command.
    void turnKnob(char axis, double volts) { v_[axis - 'x'] = volts; }
    // Every X voltage set over the serial line, in order.
    std::vector<double> xHistory() {
        std::lock_guard<std::mutex> lock(historyMutex_);
        return xHistory_;
    }
    // Like pulling the USB cable: the device stops answering.
    void unplug() { quit_ = true; }

private:
    void run() {
        std::string line;
        while (!quit_) {
            char c;
            if (read(master_, &c, 1) != 1) {
                std::this_thread::sleep_for(1ms);
                continue;
            }
            if (c != '\r') {
                line += c;
                continue;
            }
            std::string reply;
            if (line == "vlimit?") reply = "[ 75]";
            else if (line == "id?") reply = "MDT693B fake";
            else if (line.size() > 9 && line.substr(1, 8) == "voltage=") {
                double v = std::atof(line.c_str() + 9);
                v_[line[0] - 'x'] = v;
                std::lock_guard<std::mutex> lock(historyMutex_);
                if (line[0] == 'x') xHistory_.push_back(v);
            }
            else if (line.size() == 9 && line.substr(1, 8) == "voltage?") reply = "[" + std::to_string(v_[line[0] - 'x'].load()) + "]";
            reply += "\r>";
            write(master_, reply.data(), reply.size());
            line.clear();
        }
        close(master_);
    }

    int master_ = -1, slave_ = -1;
    std::string port_;
    std::atomic<double> v_[3] = {0.0, 0.0, 0.0};  // x, y, z volts
    std::atomic<bool> quit_{false};
    std::mutex historyMutex_;
    std::vector<double> xHistory_;
    std::thread thread_;
};

static bool waitFor(Controller& c, bool (*cond)(const Snapshot&), std::chrono::milliseconds limit) {
    auto end = std::chrono::steady_clock::now() + limit;
    while (std::chrono::steady_clock::now() < end) {
        if (cond(c.snapshot())) return true;
        std::this_thread::sleep_for(20ms);
    }
    return false;
}

int main() {
    int failures = 0;
    auto check = [&](bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    };

    FakeMdt mdt;
    Settings s;
    s.cameraBackend = "sim";
    s.stageBackend = "mdt693b";
    s.stagePort = mdt.port();
    s.settleMs = 1;
    s.longMoveSettleMs = 1;
    {
        Controller c;
        c.connect(s);
        check(waitFor(c, [](const Snapshot& x) { return x.stageOpen && x.activity == Activity::Idle; }, 3000ms),
              "connects to the MDT693B");

        // 10 um of 20 um travel at 75 V full scale -> 37.5 V.
        c.moveStage(10, 5);
        c.moveFocus(4);
        check(waitFor(c, [](const Snapshot& x) { return std::fabs(x.stageX - 10) < 1e-3 && std::fabs(x.stageZ - 4) < 1e-3; },
                      3000ms),
              "position read back from the controller");
        check(std::fabs(mdt.volts('x') - 37.5) < 1e-3, "x drive voltage 37.5 V");
        check(std::fabs(mdt.volts('y') - 18.75) < 1e-3, "y drive voltage 18.75 V");
        check(std::fabs(mdt.volts('z') - 15.0) < 1e-3, "z drive voltage 15 V");

        // Moving down overshoots by approach_um (2 um = 7.5 V) and comes back up,
        // so 6 um is reached from below like every other position.
        size_t before = mdt.xHistory().size();
        c.moveStage(6, 5);
        check(waitFor(c, [](const Snapshot& x) { return std::fabs(x.stageX - 6) < 1e-3; }, 3000ms),
              "moves down to 6 um");
        std::vector<double> h = mdt.xHistory();
        check(h.size() == before + 2 && std::fabs(h[before] - 15.0) < 1e-3 && std::fabs(h[before + 1] - 22.5) < 1e-3,
              "approaches 6 um from below via 4 um");
        // Moving up goes straight there.
        before = h.size();
        c.moveStage(8, 5);
        check(waitFor(c, [](const Snapshot& x) { return std::fabs(x.stageX - 8) < 1e-3; }, 3000ms), "moves up to 8 um");
        check(mdt.xHistory().size() == before + 1, "moves up without overshoot");

        // Someone turns the X knob: the read-out follows the real output.
        mdt.turnKnob('x', 7.5);
        check(waitFor(c, [](const Snapshot& x) { return std::fabs(x.stageX - 2) < 1e-3; }, 3000ms),
              "position follows a changed output voltage");
        c.moveStage(10, 5);
        check(waitFor(c, [](const Snapshot& x) { return std::fabs(x.stageX - 10) < 1e-3; }, 3000ms),
              "moves again after the knob was turned");

        c.runHardwareCheck(s);
        check(waitFor(c, [](const Snapshot& x) { return x.checkGeneration > 0 && x.activity == Activity::Idle; },
                      10000ms),
              "hardware check finishes");
        Snapshot snap = c.snapshot();
        bool moveOk = false, traced = false;
        for (const auto& i : snap.check)
            if (i.name.find("move test") != std::string::npos) moveOk = i.status == CheckItem::Ok;
        for (const auto& [k, v] : snap.stageFacts)
            if (k.rfind("serial", 0) == 0 && v.find("xvoltage") != std::string::npos) traced = true;
        check(moveOk, "stage move test passes on the fake MDT693B");
        check(traced, "raw serial exchanges are in the report facts");

        mdt.unplug();
        check(waitFor(c, [](const Snapshot& x) { return !x.stageOpen; }, 10000ms), "notices the lost controller");
        int errors = 0, knobWarnings = 0;
        for (const auto& l : Log::recent()) {
            if (l.level == Log::Level::Error) ++errors;
            if (l.text.find("front-panel knob") != std::string::npos) ++knobWarnings;
        }
        check(errors == 1, "reports the loss exactly once");
        check(knobWarnings == 1, "warns once about the changed output");
    }

    std::printf(failures ? "%d check(s) failed\n" : "mdt test passed\n", failures);
    for (const auto& l : Log::recent())
        if (l.level != Log::Level::Info) std::printf("  log: %s\n", l.text.c_str());
    return failures ? 1 : 0;
}
