#pragma once
#include <string>
#include <vector>

// Minimal blocking serial port (8N1, no flow control) for Windows and POSIX.
class SerialPort {
public:
    // Serial ports present on this PC: COMn on Windows, /dev/ttyUSB*, /dev/ttyACM* on Linux.
    static std::vector<std::string> listPorts();

    SerialPort() = default;
    ~SerialPort();
    SerialPort(const SerialPort&) = delete;
    SerialPort& operator=(const SerialPort&) = delete;

    void open(const std::string& port, int baud);  // throws DeviceError
    void close();
    bool isOpen() const;
    void write(const std::string& data);
    // Drops unread input, e.g. a late reply to an earlier command.
    void discardInput();
    // Reads until `terminator` is seen or `timeoutMs` passes; returns what was read.
    std::string readUntil(char terminator, int timeoutMs);

private:
#ifdef _WIN32
    void* handle_ = nullptr;
#else
    int fd_ = -1;
#endif
};
