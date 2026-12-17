#include <chrono>
#include <thread>

#include "Devices.h"
#include "Settings.h"

namespace {
class SimStage : public Stage {
public:
    explicit SimStage(const Settings& s) : travel_(s.travelUm), settleMs_(s.settleMs) {}
    StageInfo open() override { return {"Simulated stage", true, travel_}; }
    void close() override {}
    void moveTo(double x, double y, const std::atomic<bool>& stop) override {
        if (stop) throw Aborted();
        std::this_thread::sleep_for(std::chrono::milliseconds(settleMs_));
        x_ = x;
        y_ = y;
    }
    void moveZ(double z, const std::atomic<bool>& stop) override {
        if (stop) throw Aborted();
        std::this_thread::sleep_for(std::chrono::milliseconds(settleMs_));
        z_ = z;
    }
    void setSettleMs(int ms) override { settleMs_ = ms; }
    DeviceFacts describe() override { return {{"model", "Simulated stage"}}; }
    void readPosition(double& x, double& y, double& z) override {
        x = x_;
        y = y_;
        z = z_;
    }

private:
    double x_ = 0, y_ = 0, z_ = 0;
    double travel_;
    int settleMs_;
};
}

std::unique_ptr<Stage> makeSimStage(const Settings& s) { return std::make_unique<SimStage>(s); }
