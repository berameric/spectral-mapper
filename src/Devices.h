#pragma once
#include <atomic>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// Name/value pairs a device reports about itself for the support report.
using DeviceFacts = std::vector<std::pair<std::string, std::string>>;

// All device errors are thrown as DeviceError with a message an operator can act on.
struct DeviceError : std::runtime_error {
    using std::runtime_error::runtime_error;
};
// Thrown when the operator pressed Stop during a long operation.
struct Aborted : std::runtime_error {
    Aborted() : std::runtime_error("Stopped by user") {}
};

enum class TempState { Off, Cooling, Stabilized, Drift };

struct CameraInfo {
    std::string model;
    int pixels = 0;
    bool hasEM = false;
    int emGainMin = 0, emGainMax = 0;
    int tempMinC = -100, tempMaxC = 20;
};

class Camera {
public:
    virtual ~Camera() = default;
    virtual CameraInfo open() = 0;
    virtual void close() = 0;
    virtual void setCooler(bool on) = 0;
    virtual void setTargetTemp(int celsius) = 0;
    virtual float readTemp(TempState& state) = 0;
    // Returns the exposure the camera actually uses.
    virtual float setExposure(float seconds) = 0;
    virtual void setEmGain(int gain) = 0;
    // Full-vertical-binning spectrum; polls `stop` and throws Aborted.
    virtual std::vector<double> acquire(const std::atomic<bool>& stop) = 0;
    // Tells the camera the next frames are background (laser blocked). Real
    // cameras ignore it; the simulator leaves out its peak.
    virtual void setBackgroundMode(bool) {}
    // Everything useful for remote diagnosis: model, serial, SDK version, speeds...
    virtual DeviceFacts describe() { return {}; }
};

struct StageInfo {
    std::string model;
    bool closedLoop = false;
    double travelUm = 0;
};

class Stage {
public:
    virtual ~Stage() = default;
    virtual StageInfo open() = 0;
    virtual void close() = 0;
    // Blocks until the stage is at (x, y) um, or settled for open-loop stages.
    virtual void moveTo(double xUm, double yUm, const std::atomic<bool>& stop) = 0;
    // Focus axis. Mapping leaves Z where the operator set it.
    virtual void moveZ(double zUm, const std::atomic<bool>& stop) = 0;
    // Current position in um. Open-loop stages report the commanded position
    // while the measured drive voltage agrees with it.
    virtual void readPosition(double& xUm, double& yUm, double& zUm) = 0;
    // Wait after each move; the scan sets it from the window before mapping.
    virtual void setSettleMs(int ms) { (void)ms; }
    // Identity, limits and the last raw commands/replies, for remote diagnosis.
    virtual DeviceFacts describe() { return {}; }
};

struct Settings;
std::unique_ptr<Camera> makeSimCamera();
std::unique_ptr<Camera> makeAndorCamera(const Settings& s);
std::unique_ptr<Stage> makeSimStage(const Settings& s);
std::unique_ptr<Stage> makeMdt693bStage(const Settings& s);
// Closed-loop NanoMax via Thorlabs Kinesis: benchtop = BPC303, otherwise KPC101 K-Cubes.
std::unique_ptr<Stage> makeKinesisStage(const Settings& s, bool benchtop);
// Serial numbers of connected Kinesis controllers (empty if Kinesis is missing).
std::vector<std::string> listKinesisSerials(bool benchtop);
