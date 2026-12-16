// Andor SDK2 camera (Newton, iXon, ...). The SDK library is loaded at runtime
// (atmcd64d.dll on Windows, libandor.so on Linux), so building needs no SDK;
// the target PC needs the Andor driver/SDK installed.
// Works for both conventional and EMCCD Newtons: EM controls are enabled only
// when the camera reports an EM amplifier.
#include "Devices.h"
#include "Log.h"
#include "Settings.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <map>

#ifdef _WIN32
#include <windows.h>
using LibHandle = HMODULE;
static LibHandle openLib(const std::string& sdkDir) {
    if (HMODULE h = LoadLibraryA("atmcd64d.dll")) return h;
    std::vector<std::string> dirs;
    if (!sdkDir.empty()) dirs.push_back(sdkDir);
    dirs.push_back("C:\\Program Files\\Andor SDK");
    dirs.push_back("C:\\Program Files\\Andor SOLIS");
    dirs.push_back("C:\\Program Files\\Andor Driver Pack 2");
    dirs.push_back("C:\\Program Files\\Andor Driver Pack 2\\USB");
    for (std::string dir : dirs) {
        if (!dir.empty() && dir.back() != '\\' && dir.back() != '/') dir += '\\';
        std::string path = dir + "atmcd64d.dll";
        if (HMODULE h = LoadLibraryExA(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH)) {
            Log::info("Loaded Andor library from " + path);
            return h;
        }
    }
    return nullptr;
}
static void* symbol(LibHandle h, const char* name) { return reinterpret_cast<void*>(GetProcAddress(h, name)); }
static void closeLib(LibHandle h) { FreeLibrary(h); }
static const char* kLibMissing =
    "atmcd64d.dll not found. Install the Andor SDK/SOLIS (64-bit), or copy atmcd64d.dll next to SpectralMapper.exe.";
static const char* kDefaultSdkDir = "";
#else
#include <dlfcn.h>
#define WINAPI
using LibHandle = void*;
static LibHandle openLib(const std::string&) {
    for (const char* name : {"libandor.so", "/usr/local/lib/libandor.so"})
        if (void* h = dlopen(name, RTLD_NOW)) return h;
    return nullptr;
}
static void* symbol(LibHandle h, const char* name) { return dlsym(h, name); }
static void closeLib(LibHandle h) { dlclose(h); }
static const char* kLibMissing =
    "libandor.so not found. Install the Andor SDK for Linux (it puts libandor.so in /usr/local/lib).";
static const char* kDefaultSdkDir = "/usr/local/etc/andor";  // where the Linux SDK installs detector.ini
#endif

namespace {
constexpr unsigned DRV_SUCCESS = 20002;
constexpr unsigned DRV_NO_NEW_DATA = 20024;
constexpr unsigned DRV_TEMP_OFF = 20034;
constexpr unsigned DRV_TEMP_STABILIZED = 20036;
constexpr unsigned DRV_TEMP_NOT_REACHED = 20037;
constexpr unsigned DRV_TEMP_DRIFT = 20040;
constexpr unsigned DRV_TEMP_NOT_STABILIZED = 20035;

std::string andorError(unsigned code) {
    static const std::map<unsigned, const char*> names = {
        {20001, "DRV_ERROR_CODES"},     {20003, "DRV_VXDNOTINSTALLED (driver not installed)"},
        {20013, "DRV_ERROR_ACK (camera not responding)"},
        {20066, "DRV_P1INVALID"},       {20067, "DRV_P2INVALID"},
        {20068, "DRV_P3INVALID"},       {20069, "DRV_P4INVALID"},
        {20072, "DRV_ACQUIRING (camera busy)"},
        {20075, "DRV_NOT_INITIALIZED"}, {20990, "DRV_NOT_AVAILABLE"},
        {20992, "DRV_NOT_SUPPORTED"},   {20991, "DRV_NOT_SUPPORTED"},
        {20994, "DRV_USBERROR (check USB cable)"},
    };
    auto it = names.find(code);
    return std::to_string(code) + (it != names.end() ? std::string(" ") + it->second : "");
}

using Fn0 = unsigned(WINAPI*)();
using FnI = unsigned(WINAPI*)(int);
using FnF = unsigned(WINAPI*)(float);
using FnPI = unsigned(WINAPI*)(int*);
using FnPIPI = unsigned(WINAPI*)(int*, int*);
using FnII = unsigned(WINAPI*)(int, int);
using FnStr = unsigned(WINAPI*)(char*);
using FnTimings = unsigned(WINAPI*)(float*, float*, float*);
using FnPF = unsigned(WINAPI*)(float*);
using FnData = unsigned(WINAPI*)(int32_t*, unsigned long);
using FnVS = unsigned(WINAPI*)(int*, float*);
using FnHead = unsigned(WINAPI*)(char*);
using FnIIP = unsigned(WINAPI*)(int, int, int*);              // GetNumberHSSpeeds
using FnIIIF = unsigned(WINAPI*)(int, int, int, float*);      // GetHSSpeed
using FnIF = unsigned(WINAPI*)(int, float*);                  // GetVSSpeed, GetPreAmpGain
using FnU6 = unsigned(WINAPI*)(unsigned*, unsigned*, unsigned*, unsigned*, unsigned*, unsigned*);

class AndorCamera : public Camera {
public:
    explicit AndorCamera(const Settings& s) : sdkDir_(s.andorSdkDir), hsIndex_(s.hsSpeedIndex) {}
    ~AndorCamera() override { close(); }

    CameraInfo open() override {
        dll_ = openLib(sdkDir_);
        if (!dll_) throw DeviceError(kLibMissing);
        loadFunctions();

        std::string dir = sdkDir_.empty() ? kDefaultSdkDir : sdkDir_;
        check(Initialize_(dir.data()), "Initialize (is the camera on and is SOLIS closed?)");
        initialized_ = true;

        CameraInfo info;
        char head[256] = {};
        if (GetHeadModel_ && GetHeadModel_(head) == DRV_SUCCESS) info.model = head;
        if (info.model.empty()) info.model = "Andor camera";
        int w = 0, h = 0;
        check(GetDetector_(&w, &h), "GetDetector");
        info.pixels = w;
        check(GetTemperatureRange_(&info.tempMinC, &info.tempMaxC), "GetTemperatureRange");

        // Spectroscopy defaults, same as the LabVIEW program:
        // full vertical binning, single scan, internal trigger.
        check(SetReadMode_(0), "SetReadMode(FVB)");
        check(SetAcquisitionMode_(1), "SetAcquisitionMode(single scan)");
        check(SetTriggerMode_(0), "SetTriggerMode(internal)");
        int vs = 0;
        float vsUs = 0;
        if (GetFastestRecommendedVSSpeed_(&vs, &vsUs) == DRV_SUCCESS) SetVSSpeed_(vs);

        // EM amplifier present? Newton EMCCD: amp 0 = EM, 1 = conventional.
        int amps = 1;
        GetNumberAmp_(&amps);
        int lo = 0, hi = 0;
        info.hasEM = amps > 1 && GetEMGainRange_ && GetEMGainRange_(&lo, &hi) == DRV_SUCCESS && hi > lo;
        if (info.hasEM) {
            check(SetOutputAmplifier_(0), "SetOutputAmplifier(EM)");
            check(SetEMGainMode_(0), "SetEMGainMode");
            GetEMGainRange_(&lo, &hi);
            info.emGainMin = lo;
            info.emGainMax = hi;
            check(SetEMCCDGain_(lo), "SetEMCCDGain");
        }
        hasEM_ = info.hasEM;
        // Readout speed: typ 0 is the EM amplifier on EMCCDs and the only
        // amplifier otherwise. Clamp the configured index to what this
        // camera offers instead of failing on a different model.
        int nHs = 1;
        if (GetNumberHSSpeeds_ && GetNumberHSSpeeds_(0, 0, &nHs) == DRV_SUCCESS && nHs > 0 && hsIndex_ >= nHs) {
            Log::warn("camera.hs_speed_index " + std::to_string(hsIndex_) + " not available on this CCD (" +
                      std::to_string(nHs) + " speeds); using " + std::to_string(nHs - 1));
            hsIndex_ = nHs - 1;
        }
        check(SetHSSpeed_(0, std::max(0, hsIndex_)), "SetHSSpeed");
        pixels_ = w;
        info_ = info;
        return info;
    }

    void close() override {
        if (initialized_) {
            if (hasEM_) SetEMCCDGain_(0);
            ShutDown_();
            initialized_ = false;
        }
        if (dll_) {
            closeLib(dll_);
            dll_ = nullptr;
        }
    }

    void setCooler(bool on) override { check(on ? CoolerON_() : CoolerOFF_(), "Cooler"); }
    void setTargetTemp(int c) override { check(SetTemperature_(c), "SetTemperature"); }

    float readTemp(TempState& state) override {
        float t = 0;
        unsigned r = GetTemperatureF_(&t);
        switch (r) {
            case DRV_TEMP_OFF: state = TempState::Off; break;
            case DRV_TEMP_STABILIZED: state = TempState::Stabilized; break;
            case DRV_TEMP_DRIFT: state = TempState::Drift; break;
            case DRV_TEMP_NOT_REACHED:
            case DRV_TEMP_NOT_STABILIZED: state = TempState::Cooling; break;
            default: throw DeviceError("GetTemperature failed: " + andorError(r));
        }
        return t;
    }

    float setExposure(float s) override {
        check(SetExposureTime_(s), "SetExposureTime");
        float exp = 0, acc = 0, kin = 0;
        check(GetAcquisitionTimings_(&exp, &acc, &kin), "GetAcquisitionTimings");
        exposure_ = exp;
        return exp;
    }

    void setEmGain(int g) override {
        if (hasEM_) check(SetEMCCDGain_(g), "SetEMCCDGain");
    }

    std::vector<double> acquire(const std::atomic<bool>& stop) override {
        check(StartAcquisition_(), "StartAcquisition");
        auto deadline = std::chrono::steady_clock::now() +
                        std::chrono::milliseconds(int(exposure_ * 1000) + 10000);
        for (;;) {
            unsigned r = WaitForAcquisitionTimeOut_(200);
            if (r == DRV_SUCCESS) break;
            if (stop) {
                AbortAcquisition_();
                throw Aborted();
            }
            if (r != DRV_NO_NEW_DATA) {
                AbortAcquisition_();
                throw DeviceError("Acquisition failed: " + andorError(r));
            }
            if (std::chrono::steady_clock::now() > deadline) {
                AbortAcquisition_();
                throw DeviceError("Acquisition timed out. Check the USB connection.");
            }
        }
        std::vector<int32_t> raw(pixels_);
        check(GetAcquiredData_(raw.data(), static_cast<unsigned long>(raw.size())), "GetAcquiredData");
        return {raw.begin(), raw.end()};
    }

    DeviceFacts describe() override {
        DeviceFacts f;
        if (!initialized_) return f;
        auto add = [&](const std::string& k, const std::string& v) { f.emplace_back(k, v); };
        add("model", info_.model);
        int serial = 0;
        if (GetCameraSerialNumber_ && GetCameraSerialNumber_(&serial) == DRV_SUCCESS) add("serial", std::to_string(serial));
        unsigned a[6] = {};
        if (GetSoftwareVersion_ && GetSoftwareVersion_(&a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) == DRV_SUCCESS)
            add("sdk dll version", std::to_string(a[5]) + "." + std::to_string(a[4]) + "  (driver " +
                                       std::to_string(a[3]) + "." + std::to_string(a[2]) + ")");
        if (GetHardwareVersion_ && GetHardwareVersion_(&a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) == DRV_SUCCESS)
            add("firmware", std::to_string(a[4]) + " build " + std::to_string(a[5]) + ", PCB " + std::to_string(a[0]));
        add("pixels", std::to_string(info_.pixels));
        add("temperature range", std::to_string(info_.tempMinC) + " .. " + std::to_string(info_.tempMaxC) + " C");
        add("EM amplifier", info_.hasEM ? "yes, gain " + std::to_string(info_.emGainMin) + " .. " +
                                              std::to_string(info_.emGainMax)
                                        : "no");
        int amps = 0;
        if (GetNumberAmp_(&amps) == DRV_SUCCESS) add("amplifiers", std::to_string(amps));
        for (int typ = 0; typ < std::max(1, amps); ++typ) {
            int n = 0;
            if (!GetNumberHSSpeeds_ || GetNumberHSSpeeds_(0, typ, &n) != DRV_SUCCESS) continue;
            std::string list;
            for (int i = 0; i < n; ++i) {
                float mhz = 0;
                if (GetHSSpeed_ && GetHSSpeed_(0, typ, i, &mhz) == DRV_SUCCESS)
                    list += (i ? ", " : "") + std::to_string(i) + ": " + std::to_string(mhz) + " MHz";
            }
            add("readout speeds (amp " + std::to_string(typ) + ")", list);
        }
        add("readout speed in use", std::to_string(hsIndex_));
        int nVs = 0;
        if (GetNumberVSSpeeds_ && GetNumberVSSpeeds_(&nVs) == DRV_SUCCESS) {
            std::string list;
            for (int i = 0; i < nVs; ++i) {
                float us = 0;
                if (GetVSSpeed_ && GetVSSpeed_(i, &us) == DRV_SUCCESS)
                    list += (i ? ", " : "") + std::to_string(us) + " us";
            }
            add("vertical shift speeds", list);
        }
        int nPre = 0;
        if (GetNumberPreAmpGains_ && GetNumberPreAmpGains_(&nPre) == DRV_SUCCESS) {
            std::string list;
            for (int i = 0; i < nPre; ++i) {
                float g = 0;
                if (GetPreAmpGain_ && GetPreAmpGain_(i, &g) == DRV_SUCCESS) list += (i ? ", " : "") + std::to_string(g);
            }
            add("pre-amp gains", list);
        }
        add("exposure in use", std::to_string(exposure_) + " s");
        return f;
    }

private:
    template <typename F>
    void load(F& fn, const char* name, bool required = true) {
        fn = reinterpret_cast<F>(symbol(dll_, name));
        if (!fn && required) throw DeviceError(std::string("atmcd64d.dll is missing ") + name);
    }
    void loadFunctions() {
        load(Initialize_, "Initialize");
        load(ShutDown_, "ShutDown");
        load(GetHeadModel_, "GetHeadModel", false);
        load(GetDetector_, "GetDetector");
        load(GetTemperatureRange_, "GetTemperatureRange");
        load(CoolerON_, "CoolerON");
        load(CoolerOFF_, "CoolerOFF");
        load(SetTemperature_, "SetTemperature");
        load(GetTemperatureF_, "GetTemperatureF");
        load(SetReadMode_, "SetReadMode");
        load(SetAcquisitionMode_, "SetAcquisitionMode");
        load(SetTriggerMode_, "SetTriggerMode");
        load(SetExposureTime_, "SetExposureTime");
        load(GetAcquisitionTimings_, "GetAcquisitionTimings");
        load(GetFastestRecommendedVSSpeed_, "GetFastestRecommendedVSSpeed");
        load(SetVSSpeed_, "SetVSSpeed");
        load(SetHSSpeed_, "SetHSSpeed");
        load(GetNumberAmp_, "GetNumberAmp");
        load(SetOutputAmplifier_, "SetOutputAmplifier");
        load(GetEMGainRange_, "GetEMGainRange", false);
        load(SetEMGainMode_, "SetEMGainMode", false);
        load(SetEMCCDGain_, "SetEMCCDGain", false);
        load(StartAcquisition_, "StartAcquisition");
        load(WaitForAcquisitionTimeOut_, "WaitForAcquisitionTimeOut");
        load(AbortAcquisition_, "AbortAcquisition");
        load(GetAcquiredData_, "GetAcquiredData");
        // Only used for capability checks and the support report.
        load(GetNumberHSSpeeds_, "GetNumberHSSpeeds", false);
        load(GetHSSpeed_, "GetHSSpeed", false);
        load(GetNumberVSSpeeds_, "GetNumberVSSpeeds", false);
        load(GetVSSpeed_, "GetVSSpeed", false);
        load(GetNumberPreAmpGains_, "GetNumberPreAmpGains", false);
        load(GetPreAmpGain_, "GetPreAmpGain", false);
        load(GetCameraSerialNumber_, "GetCameraSerialNumber", false);
        load(GetSoftwareVersion_, "GetSoftwareVersion", false);
        load(GetHardwareVersion_, "GetHardwareVersion", false);
    }
    static void check(unsigned code, const char* what) {
        if (code != DRV_SUCCESS) throw DeviceError(std::string(what) + " failed: " + andorError(code));
    }

    std::string sdkDir_;
    int hsIndex_;
    LibHandle dll_ = nullptr;
    bool initialized_ = false, hasEM_ = false;
    int pixels_ = 0;
    float exposure_ = 1;
    CameraInfo info_;

    FnStr Initialize_{};
    Fn0 ShutDown_{};
    FnHead GetHeadModel_{};
    FnPIPI GetDetector_{}, GetTemperatureRange_{}, GetEMGainRange_{};
    Fn0 CoolerON_{}, CoolerOFF_{}, StartAcquisition_{}, AbortAcquisition_{};
    FnI SetTemperature_{}, SetReadMode_{}, SetAcquisitionMode_{}, SetTriggerMode_{}, SetVSSpeed_{},
        SetOutputAmplifier_{}, SetEMGainMode_{}, SetEMCCDGain_{}, WaitForAcquisitionTimeOut_{};
    FnPF GetTemperatureF_{};
    FnF SetExposureTime_{};
    FnTimings GetAcquisitionTimings_{};
    FnVS GetFastestRecommendedVSSpeed_{};
    FnII SetHSSpeed_{};
    FnPI GetNumberAmp_{};
    FnData GetAcquiredData_{};
    FnIIP GetNumberHSSpeeds_{};
    FnIIIF GetHSSpeed_{};
    FnPI GetNumberVSSpeeds_{}, GetNumberPreAmpGains_{}, GetCameraSerialNumber_{};
    FnIF GetVSSpeed_{}, GetPreAmpGain_{};
    FnU6 GetSoftwareVersion_{}, GetHardwareVersion_{};
};
}

std::unique_ptr<Camera> makeAndorCamera(const Settings& s) { return std::make_unique<AndorCamera>(s); }
