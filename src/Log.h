#pragma once
#include <string>
#include <vector>

// Thread-safe log: appends to a file next to the exe and keeps the last
// lines in memory for the on-screen log panel.
namespace Log {
enum class Level { Info, Warn, Error };

void open(const std::string& path);
void write(Level level, const std::string& msg);
inline void info(const std::string& m) { write(Level::Info, m); }
inline void warn(const std::string& m) { write(Level::Warn, m); }
inline void error(const std::string& m) { write(Level::Error, m); }

struct Line {
    unsigned long seq;  // increases by one per line, lets the UI append only new lines
    Level level;
    std::string text;
};
std::vector<Line> recent();
}
