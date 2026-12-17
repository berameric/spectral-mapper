#include "SerialPort.h"

#include <chrono>
#include <cstdlib>
#include <cstring>

#include "Devices.h"

#ifdef _WIN32
#include <windows.h>

#include <algorithm>

std::vector<std::string> SerialPort::listPorts() {
    // QueryDosDevice lists every DOS device name; keep the COMn ones.
    std::vector<char> buf(65536);
    DWORD n = QueryDosDeviceA(nullptr, buf.data(), DWORD(buf.size()));
    std::vector<std::string> ports;
    for (const char* p = buf.data(); n && *p; p += std::strlen(p) + 1)
        if (std::strncmp(p, "COM", 3) == 0) ports.push_back(p);
    std::sort(ports.begin(), ports.end(), [](const std::string& a, const std::string& b) {
        return std::atoi(a.c_str() + 3) < std::atoi(b.c_str() + 3);
    });
    return ports;
}

void SerialPort::open(const std::string& port, int baud) {
    close();
    // "\\.\" prefix is required for COM10 and above.
    std::string path = "\\\\.\\" + port;
    HANDLE h = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        throw DeviceError("Cannot open " + port + ". Check the port name in Device Manager and the USB cable.");
    DCB dcb{};
    dcb.DCBlength = sizeof dcb;
    GetCommState(h, &dcb);
    dcb.BaudRate = DWORD(baud);
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fOutX = dcb.fInX = FALSE;
    COMMTIMEOUTS to{};
    to.ReadIntervalTimeout = MAXDWORD;  // ReadFile returns immediately with what is available
    to.WriteTotalTimeoutConstant = 1000;
    if (!SetCommState(h, &dcb) || !SetCommTimeouts(h, &to)) {
        CloseHandle(h);
        throw DeviceError("Cannot configure " + port);
    }
    PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);
    handle_ = h;
}

void SerialPort::close() {
    if (handle_) CloseHandle(handle_);
    handle_ = nullptr;
}

bool SerialPort::isOpen() const { return handle_ != nullptr; }

void SerialPort::write(const std::string& data) {
    DWORD n = 0;
    if (!WriteFile(handle_, data.data(), DWORD(data.size()), &n, nullptr) || n != data.size())
        throw DeviceError("Serial write failed");
}

void SerialPort::discardInput() { PurgeComm(handle_, PURGE_RXCLEAR); }

static size_t readSome(void* h, char* buf, size_t len) {
    DWORD n = 0;
    if (!ReadFile(h, buf, DWORD(len), &n, nullptr)) throw DeviceError("Serial read failed");
    if (n == 0) Sleep(5);
    return n;
}
#define SERIAL_HANDLE handle_

#else
#include <fcntl.h>
#include <glob.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <thread>

std::vector<std::string> SerialPort::listPorts() {
    std::vector<std::string> ports;
    for (const char* pattern : {"/dev/ttyUSB*", "/dev/ttyACM*", "/dev/cu.usbserial*", "/dev/cu.usbmodem*"}) {
        glob_t g{};
        if (glob(pattern, 0, nullptr, &g) == 0)
            for (size_t i = 0; i < g.gl_pathc; ++i) ports.push_back(g.gl_pathv[i]);
        globfree(&g);
    }
    return ports;
}

void SerialPort::open(const std::string& port, int baud) {
    close();
    int fd = ::open(port.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0 && (errno == EACCES || errno == EPERM))
        throw DeviceError("No permission to open " + port +
                          ". On Linux add your user to the 'dialout' group "
                          "(sudo usermod -aG dialout $USER), then log out and in again.");
    if (fd < 0) throw DeviceError("Cannot open " + port + ". Check the port name and the USB cable.");
    termios t{};
    tcgetattr(fd, &t);
    cfmakeraw(&t);
    speed_t sp = baud == 9600 ? B9600 : baud == 19200 ? B19200 : baud == 38400 ? B38400
               : baud == 57600 ? B57600 : B115200;
    cfsetispeed(&t, sp);
    cfsetospeed(&t, sp);
    t.c_cflag |= CLOCAL | CREAD;
    tcsetattr(fd, TCSANOW, &t);
    tcflush(fd, TCIOFLUSH);
    fd_ = fd;
}

void SerialPort::close() {
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
}

bool SerialPort::isOpen() const { return fd_ >= 0; }

void SerialPort::write(const std::string& data) {
    if (::write(fd_, data.data(), data.size()) != ssize_t(data.size())) throw DeviceError("Serial write failed");
}

void SerialPort::discardInput() { tcflush(fd_, TCIFLUSH); }

static size_t readSome(int fd, char* buf, size_t len) {
    ssize_t n = ::read(fd, buf, len);
    if (n <= 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return 0;
    }
    return size_t(n);
}
#define SERIAL_HANDLE fd_
#endif

SerialPort::~SerialPort() { close(); }

std::string SerialPort::readUntil(char terminator, int timeoutMs) {
    std::string out;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    char buf[256];
    while (std::chrono::steady_clock::now() < deadline) {
        size_t n = readSome(SERIAL_HANDLE, buf, sizeof buf);
        out.append(buf, n);
        if (out.find(terminator) != std::string::npos) break;
    }
    return out;
}
