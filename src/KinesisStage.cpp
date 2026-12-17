// Closed-loop NanoMax (strain-gauge feedback, e.g. MAX311D) through Thorlabs
// Kinesis. Two controllers are supported:
//   kpc101 - one KPC101 K-Cube per axis, serial numbers given as "X,Y,Z"
//   bpc303 - one BPC303 benchtop controller, channel 1/2/3 = X/Y/Z
// The Kinesis DLLs are loaded at runtime (from the program folder or the
// Kinesis install folder), so building needs no Kinesis SDK.
//
// On connect every axis is zeroed (strain gauge reference, ~5 s) and switched
// to closed-loop mode. Positions are sent as a fraction of the maximum travel
// (0..32767) and every move waits until the strain gauge reports the target.
#include "Devices.h"
#include "Log.h"
#include "Settings.h"

#ifdef _WIN32
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <thread>

namespace {
constexpr int kKpcTypeId = 113;  // Kinesis device type of the KPC101
constexpr short kClosedLoop = 2;  // PZ_ControlModeTypes::PZ_CloseLoop
constexpr double kFullScale = 32767.0;
const char* kKinesisDir = "C:\\Program Files\\Thorlabs\\Kinesis\\";
const char* kKinesisDir32 = "C:\\Program Files (x86)\\Thorlabs\\Kinesis\\";

// Loads a Kinesis DLL from the program folder or the Kinesis install folder.
// Its dependency Thorlabs.MotionControl.DeviceManager.dll sits next to it.
HMODULE loadKinesis(const char* dll) {
    if (HMODULE h = LoadLibraryA(dll)) return h;
    std::string path = std::string(kKinesisDir) + dll;
    if (HMODULE h = LoadLibraryExA(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH)) return h;
    std::string path32 = std::string(kKinesisDir32) + dll;
    if (GetFileAttributesA(path32.c_str()) != INVALID_FILE_ATTRIBUTES)
        throw DeviceError(std::string(dll) +
                          " was found only in Program Files (x86) (32-bit Kinesis). "
                          "Install Thorlabs Kinesis (64-bit) from thorlabs.com.");
    throw DeviceError(std::string(dll) + " not found. Install Thorlabs Kinesis (64-bit) from thorlabs.com.");
}

std::vector<std::string> splitList(const std::string& s) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ',')) {
        item.erase(0, item.find_first_not_of(" \t"));
        item.erase(item.find_last_not_of(" \t") + 1);
        if (!item.empty()) out.push_back(item);
    }
    return out;
}

// One axis = one (serial, channel) pair; channel is unused for the KPC101.
struct Axis {
    std::string serial;
    short channel = 0;
    double travelUm = 0;
};

class KinesisStage : public Stage {
public:
    KinesisStage(const Settings& s, bool benchtop)
        : benchtop_(benchtop), serials_(s.stageSerials), settleMs_(s.settleMs) {}
    ~KinesisStage() override { close(); }

    StageInfo open() override {
        dll_ = loadKinesis(benchtop_ ? "Thorlabs.MotionControl.Benchtop.Piezo.dll"
                                     : "Thorlabs.MotionControl.KCube.PiezoStrainGauge.dll");
        loadFunctions();
        if (TLI_BuildDeviceList() != 0)
            throw DeviceError("Kinesis could not list devices. Is Kinesis (the Thorlabs program) closed?");
        axes_ = benchtop_ ? findBpc() : findKpc();

        if (benchtop_) {
            const char* sn = axes_[0].serial.c_str();
            if (PBC_Open(sn) != 0)
                throw DeviceError("Cannot open BPC303 " + axes_[0].serial + ". Close the Kinesis program and check the USB cable.");
            opened_.push_back(axes_[0].serial);
        } else {
            for (const auto& a : axes_) {
                if (KPC_Open(a.serial.c_str()) != 0)
                    throw DeviceError("Cannot open KPC101 " + a.serial + ". Close the Kinesis program and check the USB cable.");
                opened_.push_back(a.serial);
            }
        }
        for (auto& a : axes_) startAxis(a);
        std::this_thread::sleep_for(std::chrono::milliseconds(500));  // first status update

        // Strain-gauge feedback is required for closed loop.
        for (auto& a : axes_) {
            a.travelUm = maxTravel(a) * 0.1;  // device reports steps of 100 nm
            if (a.travelUm <= 0)
                throw DeviceError("No strain gauge reading on " + label(a) +
                                  ". Check the feedback cable between the stage and the controller.");
        }
        Log::info("Zeroing the strain gauges (about 5 s; the piezos go to 0 V)...");
        for (auto& a : axes_) zero(a);
        std::this_thread::sleep_for(std::chrono::seconds(5));
        for (auto& a : axes_)
            if (setMode(a, kClosedLoop) != 0) throw DeviceError("Cannot switch " + label(a) + " to closed loop.");

        double travel = axes_[0].travelUm;
        for (const auto& a : axes_) travel = std::min(travel, a.travelUm);
        std::string model = benchtop_ ? "BPC303 (closed loop)" : "KPC101 x" + std::to_string(axes_.size()) + " (closed loop)";
        Log::info("Closed-loop stage ready: " + model + ", travel " + std::to_string(int(std::lround(travel))) + " um");
        return {model, true, travel};
    }

    // Also runs after a failed open(), when some functions may not be loaded.
    void close() override {
        for (const auto& sn : opened_) {
            for (const auto& a : axes_)
                if (a.serial == sn) stopAxis(a);
            if (benchtop_ && PBC_Close) PBC_Close(sn.c_str());
            if (!benchtop_ && KPC_Close) KPC_Close(sn.c_str());
        }
        opened_.clear();
        axes_.clear();
        if (dll_) FreeLibrary(dll_);
        dll_ = nullptr;
    }

    void moveTo(double x, double y, const std::atomic<bool>& stop) override {
        moveAxes({{0, x}, {1, y}}, stop);
    }

    void moveZ(double z, const std::atomic<bool>& stop) override {
        if (axes_.size() < 3) throw DeviceError("This stage has no Z axis connected.");
        moveAxes({{2, z}}, stop);
    }

    void setSettleMs(int ms) override { settleMs_ = ms; }

    void readPosition(double& x, double& y, double& z) override {
        x = position(axes_[0]);
        y = position(axes_[1]);
        z = axes_.size() > 2 ? position(axes_[2]) : 0.0;
    }

    DeviceFacts describe() override {
        DeviceFacts f{{"model", benchtop_ ? "Thorlabs BPC303 (closed loop)" : "Thorlabs KPC101 (closed loop)"},
                      {"serials setting", serials_}};
        const char* names[] = {"X", "Y", "Z"};
        for (size_t i = 0; i < axes_.size(); ++i) {
            const Axis& a = axes_[i];
            char buf[160];
            std::snprintf(buf, sizeof buf, "%s, max travel %.1f um, mode %d, position %.3f um", label(a).c_str(),
                          a.travelUm, int(getMode(a)), position(a));
            f.emplace_back(std::string("axis ") + names[i], buf);
        }
        for (const auto& sn : opened_) {
            DWORD fw = benchtop_ ? PBC_GetFirmwareVersion(sn.c_str()) : KPC_GetFirmwareVersion(sn.c_str());
            f.emplace_back("firmware " + sn, std::to_string((fw >> 16) & 0xFF) + "." + std::to_string((fw >> 8) & 0xFF) +
                                                 "." + std::to_string(fw & 0xFF));
        }
        return f;
    }

private:
    // Serial numbers: from settings ("auto" or empty = find them).
    std::vector<Axis> findKpc() {
        std::vector<std::string> sns = splitList(serials_);
        if (sns.empty() || sns[0] == "auto") {
            char buf[1024] = {};
            TLI_GetDeviceListByTypeExt(buf, sizeof buf, kKpcTypeId);
            sns = splitList(buf);
            std::sort(sns.begin(), sns.end());
            if (sns.size() < 2)
                throw DeviceError("Found " + std::to_string(sns.size()) +
                                  " KPC101 K-Cube(s); need one per axis (X, Y and Z). Check USB cables and power.");
            Log::warn("KPC101 serials found automatically and assigned in this order: X, Y, Z = " + join(sns) +
                      ". If the axes are swapped, set the order in the Serial field (\"X,Y,Z\").");
        }
        if (sns.size() > 3) sns.resize(3);
        std::vector<Axis> axes;
        for (const auto& sn : sns) axes.push_back({sn, 0, 0});
        return axes;
    }

    std::vector<Axis> findBpc() {
        std::vector<std::string> sns = splitList(serials_);
        std::string sn;
        if (!sns.empty() && sns[0] != "auto") {
            sn = sns[0];
        } else {
            char buf[1024] = {};
            TLI_GetDeviceListExt(buf, sizeof buf);
            for (const auto& s : splitList(buf))
                if (s.rfind("71", 0) == 0) sn = s;  // BPC30x serial numbers start with 71
            if (sn.empty())
                throw DeviceError("No BPC303 found. Check the USB cable and power, or enter its serial number.");
        }
        return {{sn, 1, 0}, {sn, 2, 0}, {sn, 3, 0}};
    }

    void moveAxes(std::vector<std::pair<int, double>> targets, const std::atomic<bool>& stop) {
        if (stop) throw Aborted();
        for (auto& [i, um] : targets) {
            const Axis& a = axes_.at(i);
            if (um < 0 || um > a.travelUm)
                throw DeviceError("Position " + fmt(um) + " um is outside 0.." + fmt(a.travelUm) + " um");
            setPosition(a, WORD(std::lround(um / a.travelUm * kFullScale)));
        }
        // Closed loop: wait until the strain gauge reports the target.
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        for (;;) {
            bool there = true;
            for (auto& [i, um] : targets) {
                const Axis& a = axes_[i];
                double tol = std::max(0.02, a.travelUm * 0.001);
                there &= std::fabs(position(a) - um) <= tol;
            }
            if (there) break;
            if (stop) throw Aborted();
            if (std::chrono::steady_clock::now() > deadline) {
                const Axis& a = axes_[targets[0].first];
                throw DeviceError(label(a) + " did not reach " + fmt(targets[0].second) + " um (reads " +
                                  fmt(position(a)) + " um). Check the feedback cable and that the controller is in closed loop.");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(settleMs_));
    }

    // Per-axis calls, routed to the K-Cube or benchtop API.
    void startAxis(const Axis& a) {
        if (benchtop_) {
            PBC_StartPolling(a.serial.c_str(), a.channel, 100);
            PBC_ClearMessageQueue(a.serial.c_str(), a.channel);
            PBC_EnableChannel(a.serial.c_str(), a.channel);
        } else {
            KPC_StartPolling(a.serial.c_str(), 100);
            KPC_ClearMessageQueue(a.serial.c_str());
            KPC_Enable(a.serial.c_str());
        }
    }
    void stopAxis(const Axis& a) {
        if (benchtop_ && PBC_StopPolling) PBC_StopPolling(a.serial.c_str(), a.channel);
        if (!benchtop_ && KPC_StopPolling) KPC_StopPolling(a.serial.c_str());
    }
    WORD maxTravel(const Axis& a) {
        return benchtop_ ? PBC_GetMaximumTravel(a.serial.c_str(), a.channel) : KPC_GetMaximumTravel(a.serial.c_str());
    }
    void zero(const Axis& a) {
        benchtop_ ? (void)PBC_SetZero(a.serial.c_str(), a.channel) : (void)KPC_SetZero(a.serial.c_str());
    }
    short setMode(const Axis& a, short mode) {
        return benchtop_ ? PBC_SetPositionControlMode(a.serial.c_str(), a.channel, mode)
                         : KPC_SetPositionControlMode(a.serial.c_str(), mode);
    }
    short getMode(const Axis& a) {
        return benchtop_ ? PBC_GetPositionControlMode(a.serial.c_str(), a.channel)
                         : KPC_GetPositionControlMode(a.serial.c_str());
    }
    void setPosition(const Axis& a, WORD counts) {
        short r = benchtop_ ? PBC_SetPosition(a.serial.c_str(), a.channel, short(counts))
                            : KPC_SetPosition(a.serial.c_str(), counts);
        if (r != 0) throw DeviceError("Move command failed on " + label(a) + " (Kinesis error " + std::to_string(r) + ")");
    }
    double position(const Axis& a) {
        double counts = benchtop_ ? double(PBC_GetPosition(a.serial.c_str(), a.channel))
                                  : double(KPC_GetPosition(a.serial.c_str()));
        return counts / kFullScale * a.travelUm;
    }

    std::string label(const Axis& a) const {
        return benchtop_ ? "BPC303 " + a.serial + " channel " + std::to_string(a.channel) : "KPC101 " + a.serial;
    }
    static std::string fmt(double v) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%.3f", v);
        return buf;
    }
    static std::string join(const std::vector<std::string>& v) {
        std::string s;
        for (const auto& x : v) s += (s.empty() ? "" : ",") + x;
        return s;
    }

    template <typename F>
    void load(F& fn, const char* name) {
        fn = reinterpret_cast<F>(GetProcAddress(dll_, name));
        if (!fn) throw DeviceError(std::string("Kinesis DLL is missing ") + name + ". Update Thorlabs Kinesis.");
    }
    void loadFunctions() {
        load(TLI_BuildDeviceList, "TLI_BuildDeviceList");
        load(TLI_GetDeviceListExt, "TLI_GetDeviceListExt");
        load(TLI_GetDeviceListByTypeExt, "TLI_GetDeviceListByTypeExt");
        if (benchtop_) {
            load(PBC_Open, "PBC_Open");
            load(PBC_Close, "PBC_Close");
            load(PBC_StartPolling, "PBC_StartPolling");
            load(PBC_StopPolling, "PBC_StopPolling");
            load(PBC_ClearMessageQueue, "PBC_ClearMessageQueue");
            load(PBC_EnableChannel, "PBC_EnableChannel");
            load(PBC_GetMaximumTravel, "PBC_GetMaximumTravel");
            load(PBC_SetZero, "PBC_SetZero");
            load(PBC_SetPositionControlMode, "PBC_SetPositionControlMode");
            load(PBC_GetPositionControlMode, "PBC_GetPositionControlMode");
            load(PBC_SetPosition, "PBC_SetPosition");
            load(PBC_GetPosition, "PBC_GetPosition");
            load(PBC_GetFirmwareVersion, "PBC_GetFirmwareVersion");
        } else {
            load(KPC_Open, "KPC_Open");
            load(KPC_Close, "KPC_Close");
            load(KPC_StartPolling, "KPC_StartPolling");
            load(KPC_StopPolling, "KPC_StopPolling");
            load(KPC_ClearMessageQueue, "KPC_ClearMessageQueue");
            load(KPC_Enable, "KPC_Enable");
            load(KPC_GetMaximumTravel, "KPC_GetMaximumTravel");
            load(KPC_SetZero, "KPC_SetZero");
            load(KPC_SetPositionControlMode, "KPC_SetPositionControlMode");
            load(KPC_GetPositionControlMode, "KPC_GetPositionControlMode");
            load(KPC_SetPosition, "KPC_SetPosition");
            load(KPC_GetPosition, "KPC_GetPosition");
            load(KPC_GetFirmwareVersion, "KPC_GetFirmwareVersion");
        }
    }

    bool benchtop_;
    std::string serials_;
    int settleMs_;
    HMODULE dll_ = nullptr;
    std::vector<Axis> axes_;
    std::vector<std::string> opened_;

    // Signatures from Thorlabs.MotionControl.KCube.PiezoStrainGauge.h and
    // Thorlabs.MotionControl.Benchtop.Piezo.h (Kinesis). PZ_ControlModeTypes is a short enum.
    short(__cdecl* TLI_BuildDeviceList)() = nullptr;
    short(__cdecl* TLI_GetDeviceListExt)(char*, DWORD) = nullptr;
    short(__cdecl* TLI_GetDeviceListByTypeExt)(char*, DWORD, int) = nullptr;

    short(__cdecl* KPC_Open)(const char*) = nullptr;
    void(__cdecl* KPC_Close)(const char*) = nullptr;
    bool(__cdecl* KPC_StartPolling)(const char*, int) = nullptr;
    void(__cdecl* KPC_StopPolling)(const char*) = nullptr;
    void(__cdecl* KPC_ClearMessageQueue)(const char*) = nullptr;
    short(__cdecl* KPC_Enable)(const char*) = nullptr;
    WORD(__cdecl* KPC_GetMaximumTravel)(const char*) = nullptr;
    bool(__cdecl* KPC_SetZero)(const char*) = nullptr;
    short(__cdecl* KPC_SetPositionControlMode)(const char*, short) = nullptr;
    short(__cdecl* KPC_GetPositionControlMode)(const char*) = nullptr;
    short(__cdecl* KPC_SetPosition)(const char*, WORD) = nullptr;
    WORD(__cdecl* KPC_GetPosition)(const char*) = nullptr;
    DWORD(__cdecl* KPC_GetFirmwareVersion)(const char*) = nullptr;

    short(__cdecl* PBC_Open)(const char*) = nullptr;
    void(__cdecl* PBC_Close)(const char*) = nullptr;
    bool(__cdecl* PBC_StartPolling)(const char*, short, int) = nullptr;
    void(__cdecl* PBC_StopPolling)(const char*, short) = nullptr;
    short(__cdecl* PBC_ClearMessageQueue)(const char*, short) = nullptr;
    short(__cdecl* PBC_EnableChannel)(const char*, short) = nullptr;
    WORD(__cdecl* PBC_GetMaximumTravel)(const char*, short) = nullptr;
    short(__cdecl* PBC_SetZero)(const char*, short) = nullptr;
    short(__cdecl* PBC_SetPositionControlMode)(const char*, short, short) = nullptr;
    short(__cdecl* PBC_GetPositionControlMode)(const char*, short) = nullptr;
    short(__cdecl* PBC_SetPosition)(const char*, short, short) = nullptr;
    short(__cdecl* PBC_GetPosition)(const char*, short) = nullptr;
    DWORD(__cdecl* PBC_GetFirmwareVersion)(const char*) = nullptr;
};
}

std::unique_ptr<Stage> makeKinesisStage(const Settings& s, bool benchtop) {
    return std::make_unique<KinesisStage>(s, benchtop);
}

std::vector<std::string> listKinesisSerials(bool benchtop) {
    std::vector<std::string> out;
    try {
        HMODULE h = loadKinesis(benchtop ? "Thorlabs.MotionControl.Benchtop.Piezo.dll"
                                         : "Thorlabs.MotionControl.KCube.PiezoStrainGauge.dll");
        auto build = reinterpret_cast<short(__cdecl*)()>(GetProcAddress(h, "TLI_BuildDeviceList"));
        auto byType = reinterpret_cast<short(__cdecl*)(char*, DWORD, int)>(GetProcAddress(h, "TLI_GetDeviceListByTypeExt"));
        auto all = reinterpret_cast<short(__cdecl*)(char*, DWORD)>(GetProcAddress(h, "TLI_GetDeviceListExt"));
        char buf[1024] = {};
        if (build && build() == 0) {
            if (benchtop && all) all(buf, sizeof buf);
            if (!benchtop && byType) byType(buf, sizeof buf, kKpcTypeId);
        }
        for (const auto& sn : splitList(buf))
            if (!benchtop || sn.rfind("71", 0) == 0) out.push_back(sn);
        std::sort(out.begin(), out.end());
        FreeLibrary(h);
    } catch (const DeviceError&) {
    }
    return out;
}

#else

std::unique_ptr<Stage> makeKinesisStage(const Settings&, bool) {
    throw DeviceError("Thorlabs Kinesis (closed-loop stages) is only available on Windows.");
}

std::vector<std::string> listKinesisSerials(bool) { return {}; }

#endif
