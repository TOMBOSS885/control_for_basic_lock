#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace smart {

struct SerialPortInfo {
    std::string port;
    std::string label;
};

class SerialPort {
public:
    using LineHandler = std::function<void(const std::string&)>;
    using ErrorHandler = std::function<void(const std::string&)>;

    SerialPort() = default;
    ~SerialPort();
    SerialPort(const SerialPort&) = delete;
    SerialPort& operator=(const SerialPort&) = delete;

    static std::vector<SerialPortInfo> enumerate();
    bool open(const std::string& port, unsigned long baud, LineHandler onLine, ErrorHandler onError);
    void close();
    bool writeLine(const std::string& value);
    bool isOpen() const { return running_.load(); }

private:
    void readLoop();
    void* handle_ = reinterpret_cast<void*>(-1);
    std::atomic<bool> running_{false};
    std::thread thread_;
    std::mutex writeMutex_;
    LineHandler onLine_;
    ErrorHandler onError_;
};

} // namespace smart

