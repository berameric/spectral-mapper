#pragma once
#include <string>

// Everything the operator can set, persisted to mapping.ini next to the exe.
// Defaults match the legacy LabVIEW setup (532 nm laser, ~22.1 nm window).
struct Settings {
    // Hardware. "sim" (simulated devices) exists only for the automated tests
    // and is not offered in the window.
    std::string cameraBackend = "andor";  // andor | sim
    std::string stageBackend = "mdt693b"; // mdt693b | kpc101 | bpc303 | sim
    std::string andorSdkDir;            // folder passed to Initialize(); empty is fine for USB cameras

    // Camera
    float targetTempC = -60.0f;
    float exposureS = 1.0f;
    int emGain = 1;
    int emGainLimit = 300;           // hard ceiling, protects the EM register
    int hsSpeedIndex = 0;            // readout speed index, 0 = fastest
    float shutdownWarmTempC = -20.0f;  // camera must warm above this before ShutDown

    // Spectral axis (spectrometer is set by hand; the program only labels the axis)
    double centerNm = 544.9676;
    double spanNm = 22.1084;         // upper edge - lower edge
    double laserNm = 532.0;
    bool axisRaman = false;          // spectrum plot x axis: false = wavelength (nm), true = Raman shift (cm-1)

    // Stage
#ifdef _WIN32
    std::string stagePort = "COM3";
#else
    std::string stagePort = "/dev/ttyUSB0";
#endif
    int stageBaud = 115200;
    std::string stageSerials = "auto";  // Kinesis: KPC101 "X,Y,Z" serials or BPC303 serial; "auto" = find
    double travelUm = 20.0;          // NanoMax 300 piezo travel
    double voltsAtFullTravel = 75.0; // open-loop only: drive voltage for travelUm
    int settleMs = 200;
    // Open loop only. Piezo hysteresis makes the position depend on the
    // direction of travel, so every target is approached from below: a move
    // down first goes approachUm further down. 0 = off.
    double approachUm = 2.0;
    // Extra wait after a move longer than a quarter of the travel (e.g. the
    // jump back to the start of a row), while piezo creep dies down.
    int longMoveSettleMs = 1000;

    // Scan grid (um)
    double x0 = 0, x1 = 10, dx = 1;
    double y0 = 0, y1 = 10, dy = 1;
    std::string outputDir = "data";

    // Time series at one point
    int seriesCount = 100;
    double seriesIntervalS = 0;      // start to start; 0 = back to back

    // Window
    bool seriesMode = false;         // measurement panel shows Time series instead of Mapping
    bool showBackground = false;     // draw the stored background on the spectrum plot

    // Shown with the support report: who to send it to. An empty value in
    // mapping.ini falls back to the maintainer.
    static constexpr const char* kDefaultSupportContact = "b.berameric@gmail.com";
    std::string supportContact = kDefaultSupportContact;

    bool load(const std::string& path);
    bool save(const std::string& path) const;
};
