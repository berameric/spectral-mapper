// Simulated 1024-pixel spectrometer camera so the program can be tried
// without hardware: a Raman-like peak plus noise, slow cooling.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <thread>

#include "Devices.h"

namespace {
class SimCamera : public Camera {
public:
    CameraInfo open() override {
        CameraInfo i;
        i.model = "Simulated camera";
        i.pixels = 1024;
        i.hasEM = true;  // exercise the EM controls in simulation
        i.emGainMin = 1;
        i.emGainMax = 1000;
        return i;
    }
    void close() override {}
    void setCooler(bool on) override { cooler_ = on; }
    void setTargetTemp(int c) override { target_ = float(c); }
    float readTemp(TempState& state) override {
        float goal = cooler_ ? target_ : 20.0f;
        temp_ += std::clamp(goal - temp_, -2.0f, 2.0f);
        bool there = std::fabs(goal - temp_) < 0.5f;
        state = !cooler_ ? TempState::Off : there ? TempState::Stabilized : TempState::Cooling;
        return temp_;
    }
    float setExposure(float s) override { return exposure_ = s; }
    void setEmGain(int g) override { gain_ = g; }
    void setBackgroundMode(bool on) override { dark_ = on; }
    DeviceFacts describe() override { return {{"model", "Simulated camera"}, {"pixels", "1024"}}; }
    std::vector<double> acquire(const std::atomic<bool>& stop) override {
        auto end = std::chrono::steady_clock::now() + std::chrono::duration<float>(exposure_);
        while (std::chrono::steady_clock::now() < end) {
            if (stop) throw Aborted();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        std::normal_distribution<double> noise(0.0, 3.0);
        std::vector<double> s(1024);
        // Peak height varies from frame to frame so a simulated map shows structure.
        double peak = dark_ ? 0.0
                            : (400.0 + 300.0 * std::sin(++frame_ * 0.3)) * (0.2 + exposure_) * std::max(1, gain_ / 10);
        for (int i = 0; i < 1024; ++i) {
            double d = (i - 620) / 12.0;
            s[i] = 100.0 + peak * std::exp(-d * d) + noise(rng_);
        }
        return s;
    }

private:
    bool cooler_ = false, dark_ = false;
    float target_ = -60, temp_ = 20, exposure_ = 1;
    int gain_ = 1, frame_ = 0;
    std::mt19937 rng_{42};
};
}

std::unique_ptr<Camera> makeSimCamera() { return std::make_unique<SimCamera>(); }
