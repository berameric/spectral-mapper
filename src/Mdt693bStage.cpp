// Thorlabs MDT693B open-loop piezo controller driving a NanoMax 300.
// ASCII protocol, same commands as the LabVIEW program ("xvoltage=", "yvoltage=").
// Position is converted to drive voltage linearly: um / travel * voltsAtFullTravel.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <thread>

#include "Devices.h"
#include "Log.h"
#include "SerialPort.h"
#include "Settings.h"

namespace {
class Mdt693bStage : public Stage {
public:
    explicit Mdt693bStage(const Settings& s)
        : port_(s.stagePort), baud_(s.stageBaud), travel_(s.travelUm),
          voltsFull_(s.voltsAtFullTravel), settleMs_(s.settleMs) {}

    StageInfo open() override {
        serial_.open(port_, baud_);
        // The controller answers queries with "[value]" followed by a ">" prompt.
        std::string limit;
        try {
            limit = query("vlimit?");
        } catch (const DeviceError&) {
        }
        double vlimit = parseNumber(limit);
        if (vlimit <= 0) {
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
        // Never drive above the front-panel voltage limit switch.
        maxVolts_ = std::min(voltsFull_, vlimit);
        Log::info("MDT693B voltage limit " + std::to_string(int(vlimit)) + " V, using max " +
                  std::to_string(maxVolts_) + " V");
        return {"Thorlabs MDT693B (open loop)", false, travel_};
    }

    void close() override { serial_.close(); }

    void moveTo(double x, double y, const std::atomic<bool>& stop) override {
        if (stop) throw Aborted();
        setVoltage('x', toVolts(x));
        setVoltage('y', toVolts(y));
        // Open loop: there is no position feedback, so wait for the piezo to settle.
        std::this_thread::sleep_for(std::chrono::milliseconds(settleMs_));
    }

    void moveZ(double z, const std::atomic<bool>& stop) override {
        if (stop) throw Aborted();
        setVoltage('z', toVolts(z));
        std::this_thread::sleep_for(std::chrono::milliseconds(settleMs_));
    }

    DeviceFacts describe() override {
        DeviceFacts f{{"model", "Thorlabs MDT693B (open loop)"},
                      {"port", port_},
                      {"baud", std::to_string(baud_)},
                      {"id", id_},
                      {"front-panel voltage limit", std::to_string(vlimit_) + " V"},
                      {"travel / volts at full travel", std::to_string(travel_) + " um / " + std::to_string(voltsFull_) + " V"},
                      {"settle time", std::to_string(settleMs_) + " ms"}};
        int i = 0;
        for (const auto& t : trace_) f.emplace_back("serial " + std::to_string(++i), t);
        return f;
    }

    void readPosition(double& x, double& y, double& z) override {
        x = parseNumber(query("xvoltage?")) / voltsFull_ * travel_;
        y = parseNumber(query("yvoltage?")) / voltsFull_ * travel_;
        z = parseNumber(query("zvoltage?")) / voltsFull_ * travel_;
    }

private:
    double toVolts(double um) const {
        if (um < 0 || um > travel_) throw DeviceError("Position " + std::to_string(um) + " um is outside 0.." +
                                                      std::to_string(travel_) + " um");
        return std::clamp(um / travel_ * voltsFull_, 0.0, maxVolts_);
    }
    void setVoltage(char axis, double volts) {
        char cmd[48];
        std::snprintf(cmd, sizeof cmd, "%cvoltage=%.3f", axis, volts);
        query(cmd);
    }
    // Sends a command and waits for the ">" prompt. A missed reply is retried
    // once (USB-serial adapters occasionally drop a byte) before giving up.
    std::string query(const std::string& cmd) {
        for (int attempt = 0; attempt < 2; ++attempt) {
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
    static double parseNumber(const std::string& s) {
        size_t open = s.find('[');
        const char* p = s.c_str() + (open == std::string::npos ? 0 : open + 1);
        while (*p && !(*p >= '0' && *p <= '9') && *p != '-' && *p != '.') ++p;
        return *p ? std::atof(p) : -1;
    }

    SerialPort serial_;
    std::string port_;
    int baud_;
    double travel_, voltsFull_, maxVolts_ = 0, vlimit_ = 0;
    std::string id_ = "(no answer to id?)";
    std::deque<std::string> trace_;
    int settleMs_;
};
}

std::unique_ptr<Stage> makeMdt693bStage(const Settings& s) { return std::make_unique<Mdt693bStage>(s); }
