// End-to-end run on simulated hardware: connect, take background, map a
// 3 x 2 grid, and check the files in the output folder.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "Controller.h"
#include "Log.h"

namespace fs = std::filesystem;
using namespace std::chrono_literals;

static bool waitIdle(Controller& c, std::chrono::seconds limit) {
    auto end = std::chrono::steady_clock::now() + limit;
    std::this_thread::sleep_for(100ms);
    while (std::chrono::steady_clock::now() < end) {
        if (c.snapshot().activity == Activity::Idle) return true;
        std::this_thread::sleep_for(50ms);
    }
    return false;
}

int main() {
    fs::path out = fs::temp_directory_path() / "spectral_mapper_scan_test";
    fs::remove_all(out);

    Settings s;
    s.cameraBackend = s.stageBackend = "sim";
    s.exposureS = 0.02f;
    s.settleMs = 1;
    s.x0 = 0, s.x1 = 2, s.dx = 1;
    s.y0 = 5, s.y1 = 6, s.dy = 1;
    s.outputDir = out.string();

    int failures = 0;
    auto check = [&](bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    };

    {
        Controller c;
        c.connect(s);
        check(waitIdle(c, 5s), "connect finishes");
        Snapshot snap = c.snapshot();
        check(snap.cameraOpen && snap.stageOpen, "sim devices connected");

        // Manual move while idle, and while live view is running.
        c.moveStage(3.5, 4.25);
        std::this_thread::sleep_for(300ms);
        snap = c.snapshot();
        check(snap.stageX == 3.5 && snap.stageY == 4.25, "manual move while idle");
        c.startLive();
        std::this_thread::sleep_for(200ms);
        c.moveStage(7, 8);
        std::this_thread::sleep_for(300ms);
        snap = c.snapshot();
        check(snap.activity == Activity::Live, "live keeps running during move");
        check(snap.stageX == 7 && snap.stageY == 8, "manual move during live");
        c.moveFocus(2.5);
        std::this_thread::sleep_for(300ms);
        snap = c.snapshot();
        check(snap.stageZ == 2.5 && snap.stageX == 7, "focus moves only Z");
        c.stop();
        check(waitIdle(c, 5s), "live stops");

        // Hardware check on simulated devices: every step passes.
        c.runHardwareCheck(s);
        check(waitIdle(c, 10s), "hardware check finishes");
        snap = c.snapshot();
        check(snap.check.size() == 6, "hardware check has 6 steps");
        bool allOk = true;
        for (const auto& i : snap.check) allOk &= i.status == CheckItem::Ok;
        check(allOk, "all hardware check steps pass on simulated devices");
        check(!snap.cameraFacts.empty() && !snap.stageFacts.empty(), "device facts collected");

        c.acquireBackground();
        check(waitIdle(c, 5s), "background finishes");
        check(c.snapshot().hasBackground, "background stored");

        c.startScan(s);
        check(waitIdle(c, 10s), "scan finishes");
        snap = c.snapshot();
        check(snap.scanDone == 6, "6 points scanned");

        size_t txt = 0;
        bool info = false;
        for (const auto& e : fs::directory_iterator(snap.scanFolder)) {
            std::string name = e.path().filename().string();
            if (name == "scan_info.txt") info = true;
            else if (e.path().extension() == ".txt") ++txt;
        }
        check(txt == 6, "6 spectrum files written");
        check(info, "scan_info.txt written");
        check(fs::exists(fs::path(snap.scanFolder) / "2.000x-6.000y.txt"), "legacy file name");

        // Stop must interrupt a running scan.
        s.x1 = 20, s.y1 = 20;
        c.startScan(s);
        std::this_thread::sleep_for(300ms);
        c.stop();
        check(waitIdle(c, 5s), "stop interrupts a scan");
        check(c.snapshot().scanDone < c.snapshot().grid.points(), "scan was cut short");

        // Manual moves after Stop (while idle) must not fail with "Stopped by user".
        c.moveStage(7.5, 8.5);
        c.moveFocus(4.2);
        std::this_thread::sleep_for(250ms);
        snap = c.snapshot();
        check(std::abs(snap.stageX - 7.5) < 0.01 && std::abs(snap.stageY - 8.5) < 0.01,
              "manual XY move works right after stop");
        check(std::abs(snap.stageZ - 4.2) < 0.01, "manual Z move works right after stop");

        // Time series: 4 spectra, one every 0.15 s, at the current position.
        auto csvRows = [](const std::string& folder) {
            std::ifstream in(fs::path(folder) / "times.csv");
            std::vector<std::string> rows;
            for (std::string line; std::getline(in, line);) rows.push_back(line);
            return rows;
        };
        s.seriesCount = 4;
        s.seriesIntervalS = 0.15;
        c.startTimeSeries(s);
        check(waitIdle(c, 10s), "time series finishes");
        snap = c.snapshot();
        check(snap.seriesDone == 4 && snap.seriesTotal == 4, "4 spectra in the time series");
        check(fs::path(snap.seriesFolder).filename().string().rfind("series_", 0) == 0, "series_<date> folder");
        check(snap.lastFolder == snap.seriesFolder, "Open shows the time series folder");
        for (const char* f : {"t0001.txt", "t0004.txt", "series_info.txt"})
            check(fs::exists(fs::path(snap.seriesFolder) / f), f);
        std::vector<std::string> rows = csvRows(snap.seriesFolder);
        check(rows.size() == 5 && rows[0] == "index,file,time,elapsed_s,ccd_temp_c", "times.csv header + 4 rows");
        if (rows.size() == 5) {
            double t1 = std::atof(rows[1].substr(rows[1].rfind(',', rows[1].rfind(',') - 1) + 1).c_str());
            double t4 = std::atof(rows[4].substr(rows[4].rfind(',', rows[4].rfind(',') - 1) + 1).c_str());
            check(rows[4].rfind("4,t0004.txt,", 0) == 0, "row names its file");
            check(t1 < 0.05 && t4 > 0.44 && t4 < 0.6, "spectra start on the interval");
        }

        // The stage stays put during a time series, and Stop keeps what was measured.
        s.seriesCount = 50;
        s.seriesIntervalS = 0.05;
        c.startTimeSeries(s);
        std::this_thread::sleep_for(200ms);
        check(c.snapshot().activity == Activity::TimeSeries, "time series running");
        c.moveStage(1, 1);
        std::this_thread::sleep_for(200ms);
        c.stop();
        check(waitIdle(c, 5s), "stop interrupts a time series");
        snap = c.snapshot();
        check(std::abs(snap.stageX - 7.5) < 0.01 && std::abs(snap.stageY - 8.5) < 0.01, "stage does not move during a time series");
        check(snap.seriesDone > 0 && snap.seriesDone < 50, "time series was cut short");
        check(csvRows(snap.seriesFolder).size() == snap.seriesDone + 1, "times.csv has every measured spectrum");

        // Connect while connected must not restart the CCD.
        auto ccdConnects = [] {
            int n = 0;
            for (const auto& l : Log::recent())
                if (l.text.find("CCD connected") != std::string::npos) ++n;
            return n;
        };
        int before = ccdConnects();
        c.connect(s);
        check(waitIdle(c, 5s), "second connect finishes");
        check(ccdConnects() == before, "connected CCD is left alone");

        // Disconnect (with cooler on) releases both devices; connect works again.
        c.setCooler(true, -60);
        c.disconnect(-20);
        check(waitIdle(c, 10s), "disconnect finishes");
        snap = c.snapshot();
        check(!snap.cameraOpen && !snap.stageOpen && !snap.coolerOn, "both devices released");
        c.connect(s);
        check(waitIdle(c, 5s), "reconnect finishes");
        snap = c.snapshot();
        check(snap.cameraOpen && snap.stageOpen, "reconnected after disconnect");
    }

    fs::remove_all(out);
    std::printf(failures ? "%d check(s) failed\n" : "scan test passed\n", failures);
    for (const auto& l : Log::recent()) std::printf("  log: %s\n", l.text.c_str());
    return failures ? 1 : 0;
}
