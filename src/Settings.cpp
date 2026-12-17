#include "Settings.h"

#include <fstream>
#include <functional>
#include <map>
#include <sstream>

namespace {
// One table drives both load and save so the two can never drift apart.
using Getter = std::function<std::string(const Settings&)>;
using Setter = std::function<void(Settings&, const std::string&)>;
struct Field {
    Getter get;
    Setter set;
};

template <typename T>
Field field(T Settings::*member) {
    return {[member](const Settings& s) {
                std::ostringstream os;
                os.precision(10);
                os << s.*member;
                return os.str();
            },
            [member](Settings& s, const std::string& v) {
                std::istringstream is(v);
                T parsed;
                if (is >> parsed) s.*member = parsed;
            }};
}

template <>
Field field(std::string Settings::*member) {
    return {[member](const Settings& s) { return s.*member; },
            [member](Settings& s, const std::string& v) { s.*member = v; }};
}

template <>
Field field(bool Settings::*member) {
    return {[member](const Settings& s) { return std::string(s.*member ? "1" : "0"); },
            [member](Settings& s, const std::string& v) { s.*member = (v == "1" || v == "true"); }};
}

const std::map<std::string, Field>& fields() {
    static const std::map<std::string, Field> table = {
        {"camera.backend", field(&Settings::cameraBackend)},
        {"camera.andor_sdk_dir", field(&Settings::andorSdkDir)},
        {"camera.target_temp_c", field(&Settings::targetTempC)},
        {"camera.exposure_s", field(&Settings::exposureS)},
        {"camera.em_gain", field(&Settings::emGain)},
        {"camera.em_gain_limit", field(&Settings::emGainLimit)},
        {"camera.hs_speed_index", field(&Settings::hsSpeedIndex)},
        {"camera.shutdown_warm_temp_c", field(&Settings::shutdownWarmTempC)},
        {"spectro.center_nm", field(&Settings::centerNm)},
        {"spectro.span_nm", field(&Settings::spanNm)},
        {"spectro.laser_nm", field(&Settings::laserNm)},
        {"spectro.axis_raman", field(&Settings::axisRaman)},
        {"stage.backend", field(&Settings::stageBackend)},
        {"stage.port", field(&Settings::stagePort)},
        {"stage.baud", field(&Settings::stageBaud)},
        {"stage.serials", field(&Settings::stageSerials)},
        {"stage.travel_um", field(&Settings::travelUm)},
        {"stage.volts_at_full_travel", field(&Settings::voltsAtFullTravel)},
        {"stage.settle_ms", field(&Settings::settleMs)},
        {"stage.approach_um", field(&Settings::approachUm)},
        {"stage.long_move_settle_ms", field(&Settings::longMoveSettleMs)},
        {"scan.x0", field(&Settings::x0)},
        {"scan.x1", field(&Settings::x1)},
        {"scan.dx", field(&Settings::dx)},
        {"scan.y0", field(&Settings::y0)},
        {"scan.y1", field(&Settings::y1)},
        {"scan.dy", field(&Settings::dy)},
        {"scan.output_dir", field(&Settings::outputDir)},
        {"series.count", field(&Settings::seriesCount)},
        {"series.interval_s", field(&Settings::seriesIntervalS)},
        {"ui.time_series_mode", field(&Settings::seriesMode)},
        {"ui.show_background", field(&Settings::showBackground)},
        {"support.contact", field(&Settings::supportContact)},
    };
    return table;
}

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
}

bool Settings::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        auto it = fields().find(trim(line.substr(0, eq)));
        if (it != fields().end()) it->second.set(*this, trim(line.substr(eq + 1)));
    }
    if (supportContact.empty()) supportContact = kDefaultSupportContact;
    return true;
}

bool Settings::save(const std::string& path) const {
    std::ofstream out(path);
    if (!out) return false;
    out << "# Spectral Mapper settings. Edit while the program is closed.\n";
    for (const auto& [key, f] : fields()) out << key << " = " << f.get(*this) << "\n";
    return true;
}
