#include "Log.h"

#include <chrono>
#include <ctime>
#include <deque>
#include <fstream>
#include <mutex>

namespace {
std::mutex g_mutex;
std::ofstream g_file;
std::deque<Log::Line> g_recent;
constexpr size_t kMaxRecent = 300;

std::string timestamp() {
    std::time_t t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    return buf;
}
}

void Log::open(const std::string& path) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_file.open(path, std::ios::app);
}

void Log::write(Level level, const std::string& msg) {
    const char* tag = level == Level::Error ? "ERROR" : level == Level::Warn ? "WARN " : "INFO ";
    std::string line = timestamp() + "  " + tag + "  " + msg;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_file) g_file << line << "\n" << std::flush;
    static unsigned long seq = 0;
    g_recent.push_back({++seq, level, line});
    if (g_recent.size() > kMaxRecent) g_recent.pop_front();
}

std::vector<Log::Line> Log::recent() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return {g_recent.begin(), g_recent.end()};
}
