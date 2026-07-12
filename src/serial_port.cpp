#include "serial_port.h"

#include <windows.h>
#include <setupapi.h>
#include <devguid.h>
#include <regstr.h>

#include <algorithm>
#include <regex>
#include <unordered_map>

namespace smart {
namespace {

std::string narrow(const wchar_t* value) {
    if (!value || !*value) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, value, -1, nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<std::size_t>(std::max(0, size)), '\0');
    if (size > 1) WideCharToMultiByte(CP_UTF8, 0, value, -1, result.data(), size, nullptr, nullptr);
    if (!result.empty() && result.back() == '\0') result.pop_back();
    return result;
}

std::string windowsError(const std::string& prefix) {
    return std::string(prefix) + " (Windows error " + std::to_string(GetLastError()) + ")";
}

} // namespace

SerialPort::~SerialPort() { close(); }

std::vector<SerialPortInfo> SerialPort::enumerate() {
    std::unordered_map<std::string, std::string> labels;
    HDEVINFO devices = SetupDiGetClassDevsW(&GUID_DEVCLASS_PORTS, nullptr, nullptr, DIGCF_PRESENT);
    if (devices != INVALID_HANDLE_VALUE) {
        SP_DEVINFO_DATA info{};
        info.cbSize = sizeof(info);
        for (DWORD i = 0; SetupDiEnumDeviceInfo(devices, i, &info); ++i) {
            wchar_t friendly[512]{};
            if (!SetupDiGetDeviceRegistryPropertyW(devices, &info, SPDRP_FRIENDLYNAME, nullptr,
                    reinterpret_cast<PBYTE>(friendly), sizeof(friendly), nullptr)) continue;
            const std::string label = narrow(friendly);
            std::smatch match;
            if (std::regex_search(label, match, std::regex(R"(\((COM\d+)\))", std::regex::icase))) {
                labels[match[1].str()] = label;
            }
        }
        SetupDiDestroyDeviceInfoList(devices);
    }

    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\SERIALCOMM", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        for (DWORD i = 0;; ++i) {
            wchar_t name[256]{};
            wchar_t data[256]{};
            DWORD nameSize = 256, dataSize = sizeof(data), type = 0;
            const LONG code = RegEnumValueW(key, i, name, &nameSize, nullptr, &type,
                                             reinterpret_cast<BYTE*>(data), &dataSize);
            if (code == ERROR_NO_MORE_ITEMS) break;
            if (code == ERROR_SUCCESS && type == REG_SZ) {
                const std::string port = narrow(data);
                if (!port.empty() && labels.find(port) == labels.end()) labels[port] = port + " - Serial Port";
            }
        }
        RegCloseKey(key);
    }

    std::vector<SerialPortInfo> result;
    for (const auto& item : labels) result.push_back({item.first, item.second});
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        const auto number = [](const std::string& p) { return std::stoi(p.substr(3)); };
        return number(a.port) < number(b.port);
    });
    return result;
}

bool SerialPort::open(const std::string& port, unsigned long baud, LineHandler onLine, ErrorHandler onError) {
    close();
    const std::string path = "\\\\.\\" + port;
    HANDLE handle = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        if (onError) onError(windowsError("Cannot open " + port));
        return false;
    }

    DCB dcb{};
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(handle, &dcb)) {
        CloseHandle(handle);
        if (onError) onError(windowsError("Cannot read serial settings"));
        return false;
    }
    dcb.BaudRate = baud;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    if (!SetCommState(handle, &dcb)) {
        CloseHandle(handle);
        if (onError) onError(windowsError("Cannot configure serial port"));
        return false;
    }
    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = 50;
    timeouts.ReadTotalTimeoutConstant = 100;
    timeouts.ReadTotalTimeoutMultiplier = 0;
    timeouts.WriteTotalTimeoutConstant = 500;
    SetCommTimeouts(handle, &timeouts);
    PurgeComm(handle, PURGE_RXCLEAR | PURGE_TXCLEAR);

    handle_ = handle;
    onLine_ = std::move(onLine);
    onError_ = std::move(onError);
    running_.store(true);
    thread_ = std::thread(&SerialPort::readLoop, this);
    return true;
}

void SerialPort::close() {
    running_.store(false);
    HANDLE handle = static_cast<HANDLE>(handle_);
    if (handle == INVALID_HANDLE_VALUE) {
        if (thread_.joinable()) thread_.join();
        return;
    }
    if (thread_.joinable()) thread_.join();
    CloseHandle(handle);
    handle_ = INVALID_HANDLE_VALUE;
}

bool SerialPort::writeLine(const std::string& value) {
    if (!running_.load()) return false;
    std::lock_guard<std::mutex> lock(writeMutex_);
    DWORD written = 0;
    HANDLE handle = static_cast<HANDLE>(handle_);
    return WriteFile(handle, value.data(), static_cast<DWORD>(value.size()), &written, nullptr) && written == value.size();
}

void SerialPort::readLoop() {
    std::string pending;
    char buffer[256];
    while (running_.load()) {
        DWORD received = 0;
        if (!ReadFile(static_cast<HANDLE>(handle_), buffer, sizeof(buffer), &received, nullptr)) {
            if (running_.load() && onError_) onError_(windowsError("Serial read failed"));
            running_.store(false);
            break;
        }
        if (received == 0) continue;
        pending.append(buffer, buffer + received);
        std::size_t end = 0;
        while ((end = pending.find_first_of("\r\n")) != std::string::npos) {
            std::string line = pending.substr(0, end);
            pending.erase(0, end + 1);
            while (!pending.empty() && (pending.front() == '\r' || pending.front() == '\n')) pending.erase(0, 1);
            if (!line.empty() && onLine_) onLine_(line);
        }
        if (pending.size() > 4096) pending.erase(0, pending.size() - 4096);
    }
}

} // namespace smart
