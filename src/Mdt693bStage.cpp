// Thorlabs MDT693B open-loop piezo controller driving a NanoMax 300.
// ASCII protocol, same commands as the LabVIEW program ("xvoltage=", "yvoltage=").
// Position is converted to drive voltage linearly: um / travel * voltsAtFullTravel.
//
// Open loop means nothing measures where the stage really is. To keep the
// positions repeatable the driver
//  - approaches every target from below (piezo hysteresis depends on direction),
//  - waits longer after long moves (piezo creep),
//  - reports the commanded position, and only falls back to the measured drive
//    voltage when it disagrees (front-panel knob, command not taken).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <initializer_list>
#include <limits>
#include <thread>

#include "Devices.h"
#include "Log.h"
#include "SerialPort.h"
#include "Settings.h"

namespace {
// Rounding slack for positions at the ends of the travel, in um.
constexpr double kEpsUm = 1e-6;
// A measured drive voltage further than this from the set one means the
// output was changed behind the program's back.
constexpr double kResyncVolts = 1.0;

class Mdt693bStage : public Stage {
public:
    explicit Mdt693bStage(const Settings& s)
        : port_(s.stagePort), baud_(s.stageBaud), travel_(s.travelUm), voltsFull_(s.voltsAtFullTravel),
          approach_(s.approachUm), settleMs_(s.settleMs), longSettleMs_(s.longMoveSettleMs) {}

    StageInfo open() override {
        serial_.open(port_, baud_);
        // The controller answers queries with "[value]" followed by a ">" prompt.
        double vlimit = std::numeric_limits<double>::quiet_NaN();
        try {
            vlimit = parseNumber(query("vlimit?"));
        } catch (const DeviceError&) {
        }
        if (!(vlimit > 0)) {
            serial_.close();
            throw DeviceError("No answer from an MDT693B on " + port_ +
                              ". Check that the controller is switched on, that this is its port, "
                              "and the baud rate (" + std::to_string(baud_) + ").");
        }
        vlimit_ = vlimit;
        try {
            id_ = trimmed(query("id?"));
            Log::info("MDT693B: " + id_);
        } catch (const DeviceError&) {
        }
        // Never drive above the front-panel voltage limit switch. A lower
        // limit shortens the usable travel instead of silently clipping moves.
        maxVolts_ = std::min(voltsFull_, vlimit);
        usable_ = travel_ * maxVolts_ / voltsFull_;
        Log::info("MDT693B voltage limit " + std::to_string(int(vlimit)) + " V, using max " +
                  std::to_string(maxVolts_) + " V");
        if (vlimit < voltsFull_)
            Log::warn("MDT693B front-panel voltage limit (" + std::to_string(int(vlimit)) + " V) is below the " +
                      std::to_string(voltsFull_) + " V needed for full travel. Usable travel is 0.." +
                      std::to_string(usable_) + " um; set the limit switch higher for the full " +
                      std::to_string(travel_) + " um.");
        // Start from wherever the outputs are now.
        for (int i = 0; i < 3; ++i) cmd_[i] = std::clamp(toUm(readVolts(i)), 0.0, usable_);
        return {"Thorlabs MDT693B (open loop)", false, usable_};
    }

    void close() override { serial_.close(); }

    void moveTo(double x, double y, const std::atomic<bool>& stop) override {
        double target[3] = {x, y, cmd_[2]};
        go(target, {0, 1}, stop);
    }

    void moveZ(double z, const std::atomic<bool>& stop) override {
        double target[3] = {cmd_[0], cmd_[1], z};
        go(target, {2}, stop);
    }

    void setSettleMs(int ms) override { settleMs_ = std::max(0, ms); }

    DeviceFacts describe() override {
        DeviceFacts f{{"model", "Thorlabs MDT693B (open loop)"},
                      {"port", port_},
                      {"baud", std::to_string(baud_)},
                      {"id", id_},
                      {"front-panel voltage limit", std::to_string(vlimit_) + " V"},
                      {"travel / volts at full travel", std::to_string(travel_) + " um / " + std::to_string(voltsFull_) + " V"},
                      {"usable travel", std::to_string(usable_) + " um"},
                      {"commanded x / y / z", std::to_string(cmd_[0]) + " / " + std::to_string(cmd_[1]) + " / " +
                                                  std::to_string(cmd_[2]) + " um"},
                      {"approach from below", std::to_string(approach_) + " um"},
                      {"settle time / after long moves", std::to_string(settleMs_) + " ms / +" +
                                                             std::to_string(longSettleMs_) + " ms"}};
        int i = 0;
        for (const auto& t : trace_) f.emplace_back("serial " + std::to_string(++i), t);
        return f;
    }

    void readPosition(double& x, double& y, double& z) override {
        double* out[3] = {&x, &y, &z};
        for (int i = 0; i < 3; ++i) {
            double volts = readVolts(i);
            bool off = std::fabs(volts - toVolts(cmd_[i])) > kResyncVolts;
            if (off) {
                if (!drifted_[i])
                    Log::warn(std::string("MDT693B ") + char('X' + i) + " output reads " + std::to_string(volts) +
                              " V but " + std::to_string(toVolts(cmd_[i])) +
                              " V was set (front-panel knob, or the command was not taken). "
                              "Showing the position from the measured voltage.");
                cmd_[i] = std::clamp(toUm(volts), 0.0, usable_);
            }
            drifted_[i] = off;
            *out[i] = cmd_[i];
        }
    }

private:
    // Moves `axes` to `target`. An axis that has to go down first goes
    // approach_ further down, so every position is reached moving up.
    void go(const double target[3], std::initializer_list<int> axes, const std::atomic<bool>& stop) {
        if (stop) throw Aborted();
        for (int i : axes) toVolts(target[i]);  // reject out-of-range targets before moving anything
        double longest = 0, below[3];
        bool overshoot = false;
        for (int i : axes) {
            below[i] = target[i];
            if (approach_ > 0 && target[i] < cmd_[i] - kEpsUm) {
                below[i] = std::max(0.0, target[i] - approach_);
                overshoot = true;
            }
            longest = std::max(longest, std::fabs(cmd_[i] - below[i]) + std::fabs(target[i] - below[i]));
        }
        if (overshoot) {
            for (int i : axes) setAxis(i, below[i]);
            std::this_thread::sleep_for(std::chrono::milliseconds(settleMs_));
            if (stop) throw Aborted();
        }
        for (int i : axes) setAxis(i, target[i]);
        // Open loop: there is no position feedback, so wait for the piezo to settle.
        int wait = settleMs_ + (longest > usable_ / 4 ? longSettleMs_ : 0);
        std::this_thread::sleep_for(std::chrono::milliseconds(wait));
    }

    void setAxis(int i, double um) {
        char cmd[48];
        std::snprintf(cmd, sizeof cmd, "%cvoltage=%.3f", 'x' + i, toVolts(um));
        query(cmd);
        cmd_[i] = um;
    }
    double readVolts(int i) {
        std::string cmd = std::string(1, char('x' + i)) + "voltage?";
        double v = parseNumber(query(cmd));
        if (std::isnan(v)) throw DeviceError("Unreadable reply from the MDT693B to \"" + cmd + "\"");
        return v;
    }
    double toUm(double volts) const { return volts / voltsFull_ * travel_; }
    double toVolts(double um) const {
        if (um < -kEpsUm || um > usable_ + kEpsUm)
            throw DeviceError("Position " + std::to_string(um) + " um is outside 0.." + std::to_string(usable_) + " um");
        return std::clamp(um / travel_ * voltsFull_, 0.0, maxVolts_);
    }
    // Sends a command and waits for the ">" prompt. A missed reply is retried
    // once (USB-serial adapters occasionally drop a byte) before giving up.
    // Unread input is dropped first so a late reply is never taken as the
    // answer to the next command.
    std::string query(const std::string& cmd) {
        for (int attempt = 0; attempt < 2; ++attempt) {
            serial_.discardInput();
            serial_.write(cmd + "\r");
            std::string reply = serial_.readUntil('>', 500);
            remember(cmd, reply.empty() ? "<no reply>" : reply);
            if (!reply.empty()) return reply;
        }
        throw DeviceError("No reply from the MDT693B to \"" + cmd + "\"");
    }
    // Last raw exchanges, shown in the support report.
    void remember(const std::string& cmd, std::string reply) {
        for (char& c : reply)
            if (c == '\r') c = '|';
        trace_.push_back(cmd + "  ->  " + reply);
        if (trace_.size() > 40) trace_.pop_front();
    }
    static std::string trimmed(std::string s) {
        for (char& c : s)
            if (c == '\r' || c == '\n' || c == '>') c = ' ';
        size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
        return a == std::string::npos ? "" : s.substr(a, b - a + 1);
    }
    // The number in a "[ 12.3]" reply, NaN if there is none.
    static double parseNumber(const std::string& s) {
        size_t open = s.find('[');
        const char* p = s.c_str() + (open == std::string::npos ? 0 : open + 1);
        while (*p && !(*p >= '0' && *p <= '9') && *p != '-' && *p != '.') ++p;
        char* end = nullptr;
        double v = std::strtod(p, &end);
        return end == p ? std::numeric_limits<double>::quiet_NaN() : v;
    }

    SerialPort serial_;
    std::string port_;
    int baud_;
    double travel_, voltsFull_, maxVolts_ = 0, vlimit_ = 0, usable_ = 0;
    double approach_;
    double cmd_[3] = {0, 0, 0};  // commanded position, um
    bool drifted_[3] = {false, false, false};
    std::string id_ = "(no answer to id?)";
    std::deque<std::string> trace_;
    int settleMs_, longSettleMs_;
};
}

std::unique_ptr<Stage> makeMdt693bStage(const Settings& s) { return std::make_unique<Mdt693bStage>(s); }
