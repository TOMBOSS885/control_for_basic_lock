#include <eui_neo.h>
#include <GLFW/glfw3.h>

#include "protocol.h"
#include "resource.h"
#include "serial_port.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <mutex>
#include <sstream>

namespace {

using Clock = std::chrono::steady_clock;

std::string embeddedIconPath;
std::string embeddedIconFontPath;

bool extractResource(int resourceId, const std::filesystem::path& destination) {
    HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
    if (resource == nullptr) return false;
    HGLOBAL loaded = LoadResource(nullptr, resource);
    const DWORD size = SizeofResource(nullptr, resource);
    const void* data = loaded != nullptr ? LockResource(loaded) : nullptr;
    if (data == nullptr || size == 0) return false;

    std::error_code error;
    std::filesystem::create_directories(destination.parent_path(), error);
    if (error) return false;
    std::ofstream output(destination, std::ios::binary | std::ios::trunc);
    if (!output) return false;
    output.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    return output.good();
}

void prepareEmbeddedAssets() {
    wchar_t localAppData[32768]{};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData,
                                                  static_cast<DWORD>(std::size(localAppData)));
    std::filesystem::path root;
    if (length > 0 && length < std::size(localAppData)) {
        root = std::filesystem::path(localAppData) / L"SmartBluetoothConsole" / L"assets-v1";
    } else {
        wchar_t temporary[MAX_PATH]{};
        GetTempPathW(MAX_PATH, temporary);
        root = std::filesystem::path(temporary) / L"SmartBluetoothConsole" / L"assets-v1";
    }

    const std::filesystem::path icon = root / L"icon.png";
    const std::filesystem::path iconFont = root / L"FontAwesome-Solid.otf";
    if (extractResource(IDR_APP_ICON_PNG, icon)) embeddedIconPath = icon.u8string();
    if (extractResource(IDR_ICON_FONT, iconFont)) embeddedIconFontPath = iconFont.u8string();
}

struct ViewState {
    std::vector<smart::SerialPortInfo> ports;
    int portIndex = 0;
    std::string baudText = "9600";
    std::string baudError;
    bool portMenuOpen = false;
    bool connected = false;
    bool protocolMatched = false;
    bool timedOut = false;
    bool darkMode = false;
    std::string connectionText = "未连接";
    smart::DeviceState device;
    std::string password;
    std::deque<std::string> log;
    std::uint64_t rxLines = 0;
    std::uint64_t statusReports = 0;
    std::uint64_t passwordSubmissions = 0;
    std::uint64_t passwordErrors = 0;
    std::uint64_t accessGranted = 0;
    std::uint64_t alarms = 0;
    std::uint64_t objectDetections = 0;
    std::uint64_t modeChanges = 0;
    std::uint64_t connectionCount = 0;
    Clock::time_point connectedAt{};
    Clock::time_point lastKnownLine{};
    Clock::time_point lastStatus{};
};

class AppModel {
public:
    AppModel() { refreshPorts(); }
    ~AppModel() { serial_.close(); }

    ViewState snapshot() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return state_;
    }

    void refreshPorts() {
        const auto ports = smart::SerialPort::enumerate();
        std::lock_guard<std::mutex> lock(mutex_);
        std::string selected;
        if (!state_.ports.empty() && state_.portIndex < static_cast<int>(state_.ports.size()))
            selected = state_.ports[state_.portIndex].port;
        state_.ports = ports;
        state_.portIndex = 0;
        for (std::size_t i = 0; i < ports.size(); ++i)
            if (ports[i].port == selected) state_.portIndex = static_cast<int>(i);
        state_.portMenuOpen = false;
        if (!state_.connected) state_.connectionText = ports.empty() ? "未发现串口" : "请选择串口并连接";
        app::requestUpdate();
    }

    void selectPort(int value) { mutate([&](ViewState& s) { s.portIndex = value; }); }
    void setBaud(const std::string& value) {
        std::string digits;
        for (char c : value) {
            if (std::isdigit(static_cast<unsigned char>(c)) && digits.size() < 7) digits.push_back(c);
        }
        mutate([&](ViewState& s) {
            s.baudText = digits;
            validateBaud(s);
        });
    }
    void setPortMenu(bool value) { mutate([&](ViewState& s) { s.portMenuOpen = value; }); }

    void clearRecords() {
        mutate([](ViewState& s) {
            s.log.clear();
            s.rxLines = s.statusReports = s.passwordSubmissions = s.passwordErrors = 0;
            s.accessGranted = s.alarms = s.objectDetections = s.modeChanges = s.connectionCount = 0;
            pushLog(s, "[系统] 统计与历史记录已清空");
        });
    }
    void toggleTheme() { mutate([](ViewState& s) { s.darkMode = !s.darkMode; }); }

    void toggleConnection() {
        ViewState copy = snapshot();
        if (copy.connected) {
            serial_.close();
            mutate([](ViewState& s) {
                s.connected = false; s.protocolMatched = false; s.timedOut = false;
                s.connectionText = "已断开"; s.password.clear();
            });
            return;
        }
        if (copy.ports.empty() || copy.portIndex >= static_cast<int>(copy.ports.size())) return;
        if (!validBaud(copy.baudText)) {
            mutate([](ViewState& s) { validateBaud(s); });
            return;
        }
        const std::string port = copy.ports[copy.portIndex].port;
        const unsigned long baud = std::stoul(copy.baudText);
        const bool opened = serial_.open(port, baud,
            [this](const std::string& line) { receive(line); },
            [this](const std::string& error) { serialError(error); });
        if (opened) mutate([&](ViewState& s) {
            s.connected = true; s.protocolMatched = false; s.timedOut = false;
            s.device = {}; s.connectedAt = Clock::now(); s.lastKnownLine = {}; s.lastStatus = {};
            ++s.connectionCount;
            s.connectionText = "串口已打开，正在识别设备...";
            pushLog(s, "[系统] 已打开 " + port + " @ " + std::to_string(baud) + " 8N1");
        });
    }

    void setPassword(const std::string& value) {
        std::string filtered;
        for (char c : value) if (c >= 32 && c <= 126 && filtered.size() < 15) filtered.push_back(c);
        mutate([&](ViewState& s) { s.password = filtered; });
    }

    void sendPassword() {
        ViewState copy = snapshot();
        if (!copy.connected || copy.password.empty() || copy.device.auth != smart::AuthState::Waiting) return;
        if (serial_.writeLine(copy.password + "\r\n")) {
            mutate([](ViewState& s) {
                ++s.passwordSubmissions;
                pushLog(s, "[发送] 已提交第 " + std::to_string(s.passwordSubmissions) + " 次密码");
                s.password.clear();
            });
        } else {
            serialError("密码发送失败");
        }
    }

    void tick() {
        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!state_.connected) return;
            const auto now = Clock::now();
            const bool noProtocol = !state_.protocolMatched && now - state_.connectedAt > std::chrono::seconds(4);
            const bool stale = state_.protocolMatched && state_.lastStatus.time_since_epoch().count() != 0 &&
                               now - state_.lastStatus > std::chrono::milliseconds(3500);
            const bool timeout = noProtocol || stale;
            if (timeout != state_.timedOut) { state_.timedOut = timeout; changed = true; }
            const std::string text = noProtocol ? "端口可用，但未识别到目标设备" :
                stale ? "设备协议匹配，但 1 秒上报已超时" :
                state_.protocolMatched ? "设备已匹配，通信正常" : "串口已打开，正在识别设备...";
            if (text != state_.connectionText) { state_.connectionText = text; changed = true; }
        }
        if (changed) app::requestUpdate();
    }

private:
    static bool validBaud(const std::string& value) {
        if (value.empty()) return false;
        try {
            const unsigned long baud = std::stoul(value);
            return baud >= 50 && baud <= 4000000;
        } catch (...) {
            return false;
        }
    }
    static void validateBaud(ViewState& state) {
        state.baudError = validBaud(state.baudText) ? std::string{} : "请输入 50 到 4000000 之间的波特率";
    }
    static std::string timeText() {
        const auto now = std::chrono::system_clock::now();
        const std::time_t value = std::chrono::system_clock::to_time_t(now);
        std::tm local{};
        localtime_s(&local, &value);
        std::ostringstream output;
        output << std::put_time(&local, "%H:%M:%S");
        return output.str();
    }
    template <typename Fn> void mutate(Fn fn) {
        { std::lock_guard<std::mutex> lock(mutex_); fn(state_); }
        app::requestUpdate();
    }
    static void pushLog(ViewState& state, std::string line) {
        state.log.push_front(timeText() + "  " + std::move(line));
        while (state.log.size() > 40) state.log.pop_back();
    }
    void receive(const std::string& line) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const smart::DeviceState before = state_.device;
            const auto parsed = smart::parseProtocolLine(line, state_.device);
            ++state_.rxLines;
            pushLog(state_, "[接收] " + line);
            if (parsed.recognized) {
                state_.protocolMatched = true;
                state_.lastKnownLine = Clock::now();
                state_.device = parsed.state;
                if (parsed.statusReport) {
                    state_.lastStatus = Clock::now();
                    ++state_.statusReports;
                }
                if (line == "PASSWORD ERROR." || line == "PASSWORD ERROR TWICE.") ++state_.passwordErrors;
                if (before.auth != smart::AuthState::Granted && parsed.state.auth == smart::AuthState::Granted)
                    ++state_.accessGranted;
                if (before.auth != smart::AuthState::Alarm && parsed.state.auth == smart::AuthState::Alarm)
                    ++state_.alarms;
                if (before.object != smart::ObjectState::Present && parsed.state.object == smart::ObjectState::Present)
                    ++state_.objectDetections;
                if (before.ambient != smart::AmbientMode::Unknown && parsed.state.ambient != smart::AmbientMode::Unknown &&
                    before.ambient != parsed.state.ambient) ++state_.modeChanges;
                state_.timedOut = false;
                state_.connectionText = "设备已匹配，通信正常";
            }
        }
        app::requestUpdate();
    }
    void serialError(const std::string& error) {
        mutate([&](ViewState& s) {
            s.connected = false; s.protocolMatched = false; s.timedOut = true;
            s.connectionText = error; pushLog(s, "[错误] " + error);
        });
    }

    mutable std::mutex mutex_;
    ViewState state_;
    smart::SerialPort serial_;
};

AppModel model;

core::Color rgb(int r, int g, int b, float a = 1.0f) {
    return {r / 255.0f, g / 255.0f, b / 255.0f, a};
}

struct Palette {
    core::Color page;
    core::Color panel;
    core::Color tile;
    core::Color tileSoft;
    core::Color border;
    core::Color text;
    core::Color muted;
    core::Color subtle;
    components::theme::ThemeColorTokens controls;
};

Palette palette(bool dark) {
    if (dark) {
        auto controls = components::theme::dark();
        controls.background = rgb(14, 17, 22);
        controls.surface = rgb(31, 36, 44);
        controls.surfaceHover = rgb(43, 50, 60);
        controls.surfaceActive = rgb(54, 63, 75);
        controls.text = rgb(250, 252, 255);
        controls.border = rgb(91, 103, 118);
        return {rgb(14, 17, 22), rgb(23, 27, 33), rgb(30, 35, 43), rgb(36, 42, 51),
                rgb(74, 84, 98), rgb(250, 252, 255), rgb(202, 211, 222), rgb(165, 177, 191), controls};
    }
    auto controls = components::theme::light();
    controls.background = rgb(244, 246, 248);
    controls.surface = rgb(255, 255, 255);
    controls.surfaceHover = rgb(238, 242, 247);
    controls.surfaceActive = rgb(224, 231, 239);
    controls.text = rgb(17, 24, 33);
    controls.border = rgb(178, 187, 198);
    return {rgb(244, 246, 248), rgb(255, 255, 255), rgb(249, 251, 253), rgb(243, 246, 250),
            rgb(196, 204, 214), rgb(17, 24, 33), rgb(66, 76, 89), rgb(91, 102, 115), controls};
}

std::string ambientText(smart::AmbientMode value) {
    return value == smart::AmbientMode::Day ? "白天" : value == smart::AmbientMode::Night ? "黑夜" : "等待数据";
}
std::string objectText(smart::ObjectState value) {
    return value == smart::ObjectState::Present ? "检测到物体" : value == smart::ObjectState::Absent ? "无物体" : "等待数据";
}
std::string authText(smart::AuthState value) {
    switch (value) { case smart::AuthState::Waiting: return "等待密码"; case smart::AuthState::Granted: return "验证通过";
        case smart::AuthState::Alarm: return "警报已触发"; default: return "无需验证"; }
}

void label(eui::Ui& ui, const std::string& id, const std::string& value, float w, float h,
           float size, core::Color color, bool center = false, int weight = 600) {
    ui.text(id).size(w, h).text(value).fontSize(size).fontWeight(weight).lineHeight(size + 5).color(color)
        .verticalAlign(core::VerticalAlign::Center)
        .horizontalAlign(center ? core::HorizontalAlign::Center : core::HorizontalAlign::Left).build();
}

void metric(eui::Ui& ui, const std::string& id, const std::string& title, const std::string& value,
            const std::string& suffix, float width, core::Color accent, const Palette& colors) {
    ui.stack(id).size(width, 108).content([&] {
        ui.rect(id + ".bg").fill().color(colors.tile).radius(8).border(1, colors.border).build();
        ui.rect(id + ".bar").size(4, 108).color(accent).radius(2).build();
        ui.column(id + ".body").position(18, 10).size(width - 32, 88).gap(2).content([&] {
            label(ui, id + ".title", title, width - 36, 22, 14, colors.muted, false, 650);
            ui.row(id + ".valueRow").size(width - 32, 52).gap(6).alignItems(core::Align::END).content([&] {
                label(ui, id + ".value", value, width - 84, 52, 25, colors.text, false, 750);
                label(ui, id + ".suffix", suffix, 42, 47, 12, colors.muted, false, 600);
            }).build();
        }).build();
    }).build();
}

void statTile(eui::Ui& ui, const std::string& id, const std::string& title,
              std::uint64_t value, float width, core::Color accent, const Palette& colors) {
    ui.stack(id).size(width, 48).content([&] {
        ui.rect(id + ".bg").fill().color(colors.tileSoft).radius(6).build();
        ui.rect(id + ".line").size(3, 48).color(accent).radius(2).build();
        ui.column(id + ".content").position(11, 4).size(width - 16, 40).content([&] {
            label(ui, id + ".title", title, width - 16, 17, 11, colors.muted, false, 650);
            label(ui, id + ".value", std::to_string(value), width - 16, 23, 18, colors.text, false, 750);
        }).build();
    }).build();
}

} // namespace

namespace app {

const DslAppConfig& dslAppConfig() {
    static DslAppConfig config = DslAppConfig{}.title("智能感知蓝牙串口控制台")
        .pageId("smart-bluetooth").windowSize(1360, 900).background(rgb(244, 246, 248))
        .fps(60).showDebugStatsInTitle(false).iconPath(embeddedIconPath.c_str())
        .fonts("", embeddedIconFontPath.c_str());
    return config;
}

void compose(eui::Ui& ui, const eui::Screen& screen) {
    const ViewState state = model.snapshot();
    const Palette colors = palette(state.darkMode);
    const float contentW = std::max(680.0f, screen.width - 40.0f);
    const float x = (screen.width - contentW) * 0.5f;
    const core::Color green = rgb(32, 145, 94), red = rgb(211, 67, 67), blue = rgb(41, 104, 196);
    const core::Color statusColor = !state.connected || state.timedOut ? red : state.protocolMatched ? green : rgb(213, 139, 35);

    ui.rect("page").size(screen.width, screen.height).color(colors.page).build();
    ui.column("layout").position(x, 18).size(contentW, screen.height - 30).gap(12).content([&] {
        ui.row("header").size(contentW, 46).alignItems(core::Align::CENTER).content([&] {
            ui.column("headerText").size(contentW - 320, 46).content([&] {
                label(ui, "title", "智能感知蓝牙串口控制台", contentW - 320, 28, 21, colors.text, false, 750);
                label(ui, "subtitle", "蓝牙串口 · MCU 状态监控", contentW - 320, 18, 12, colors.muted, false, 600);
            }).build();
            ui.row("health").size(320, 36).gap(9).alignItems(core::Align::CENTER).justifyContent(core::Align::END).content([&] {
                components::button(ui, "themeToggle").size(38, 32).text("").icon(state.darkMode ? 0xF185 : 0xF186)
                    .theme(colors.controls, false).radius(7).onClick([] { model.toggleTheme(); }).build();
                ui.rect("health.dot").size(9, 9).color(statusColor).radius(5).build();
                label(ui, "health.text", state.connectionText, 238, 34, 12, statusColor);
            }).build();
        }).build();

        ui.stack("connectionPanel").size(contentW, 82).zIndex(50).content([&] {
            ui.rect("connectionPanel.bg").fill().color(colors.panel).radius(8).border(1, colors.border).build();
            ui.row("connectionControls").position(14, 12).size(contentW - 28, 44).gap(10).alignItems(core::Align::START).content([&] {
                std::vector<std::string> portNames;
                for (const auto& port : state.ports) portNames.push_back(port.label);
                const float portW = std::clamp(contentW * 0.34f, 220.0f, 360.0f);
                const float baudW = 126.0f;
                components::dropdown(ui, "ports").size(portW, 40).items(portNames).selected(state.portIndex)
                    .placeholder("未发现可用串口").open(state.portMenuOpen).onOpenChange([](bool v) { model.setPortMenu(v); })
                    .onChange([](int v) { model.selectPort(v); }).theme(colors.controls).zIndex(100).build();
                components::input(ui, "baud").size(baudW, 40).value(state.baudText).placeholder("输入波特率")
                    .fontSize(15).theme(colors.controls)
                    .onChange([](const std::string& v) { model.setBaud(v); }).build();
                components::button(ui, "refresh").size(42, 40).text("").icon(0xF2F1).theme(colors.controls, false)
                    .radius(7).onClick([] { model.refreshPorts(); }).build();
                components::button(ui, "connect").size(132, 40).text(state.connected ? "断开连接" : "连接设备")
                    .icon(state.connected ? 0xF127 : 0xF1E6).fontSize(14).radius(7)
                    .disabled(state.ports.empty() && !state.connected).onClick([] { model.toggleConnection(); }).build();
                const float configW = std::max(70.0f, contentW - portW - baudW - 354.0f);
                label(ui, "serialConfig", "8N1 · 无校验", configW, 40, 12, colors.muted, true);
            }).build();
            ui.text("connectionHint").position(14, 57).size(contentW - 28, 18)
                .text(state.baudError.empty() ? "波特率可自定义；连接后将自动校验 MCU 协议与 1 秒心跳。" : state.baudError)
                .fontSize(11).fontWeight(600).lineHeight(15)
                .color(state.baudError.empty() ? colors.subtle : rgb(235, 82, 82)).build();
        }).build();

        const float metricW = (contentW - 36) / 4.0f;
        ui.row("metrics").size(contentW, 108).gap(12).content([&] {
            metric(ui, "ambient", "环境状态", ambientText(state.device.ambient), "", metricW,
                   state.device.ambient == smart::AmbientMode::Night ? rgb(111, 128, 190) : rgb(225, 157, 48), colors);
            metric(ui, "object", "物体检测", objectText(state.device.object), "", metricW,
                   state.device.object == smart::ObjectState::Present ? red : green, colors);
            metric(ui, "distance", "当前距离", state.device.hasDistance ? std::to_string(state.device.distanceMm) : "--", "mm", metricW, blue, colors);
            metric(ui, "light", "光照 ADC", state.device.hasLightAdc ? std::to_string(state.device.lightAdc) : "--", "ADC", metricW, rgb(26, 157, 153), colors);
        }).build();

        const bool showPassword = state.device.ambient == smart::AmbientMode::Night && state.device.auth == smart::AuthState::Waiting;
        const float lowerH = std::max(250.0f, screen.height - 296.0f);
        ui.row("lower").size(contentW, lowerH).gap(14).content([&] {
            const float leftW = contentW * 0.60f;
            ui.stack("events").size(leftW, lowerH).content([&] {
                ui.rect("events.bg").fill().color(colors.panel).radius(8).border(1, colors.border).build();
                ui.column("events.body").position(18, 14).size(leftW - 36, lowerH - 28).gap(6).content([&] {
                    label(ui, "events.title", "实时通信记录", leftW - 36, 26, 16, colors.text, false, 750);
                    for (std::size_t i = 0; i < 8; ++i) {
                        const std::string line = i < state.log.size() ? state.log[i] : (i == 0 ? "等待串口数据..." : "");
                        label(ui, "log." + std::to_string(i), line, leftW - 36, 27, 12,
                              i == 0 ? (state.darkMode ? rgb(164, 207, 255) : rgb(18, 57, 105))
                                     : (state.darkMode ? rgb(232, 237, 244) : rgb(34, 44, 57)),
                              false, i == 0 ? 700 : 600);
                    }
                }).build();
            }).build();
            const float rightW = contentW - leftW - 14;
            ui.column("rightColumn").size(rightW, lowerH).gap(10).content([&] {
                const float statsH = 132.0f;
                ui.stack("statistics").size(rightW, statsH).content([&] {
                    ui.rect("statistics.bg").fill().color(colors.panel).radius(8).border(1, colors.border).build();
                    ui.row("statistics.header").position(14, 8).size(rightW - 28, 24).alignItems(core::Align::CENTER).content([&] {
                        label(ui, "statistics.title", "会话统计", rightW - 116, 24, 14, colors.text, false, 750);
                        components::button(ui, "clearRecords").size(88, 26).text("清空记录").fontSize(11)
                            .theme(colors.controls, false).radius(6).onClick([] { model.clearRecords(); }).build();
                    }).build();
                    const float statW = (rightW - 42) / 4.0f;
                    ui.row("statistics.row1").position(12, 35).size(rightW - 24, 48).gap(6).content([&] {
                        statTile(ui, "stat.rx", "接收", state.rxLines, statW, blue, colors);
                        statTile(ui, "stat.report", "状态上报", state.statusReports, statW, rgb(26, 157, 153), colors);
                        statTile(ui, "stat.submit", "密码提交", state.passwordSubmissions, statW, rgb(139, 111, 219), colors);
                        statTile(ui, "stat.error", "密码错误", state.passwordErrors, statW, red, colors);
                    }).build();
                    ui.row("statistics.row2").position(12, 87).size(rightW - 24, 38).gap(6).content([&] {
                        const float miniW = (rightW - 42) / 4.0f;
                        statTile(ui, "stat.granted", "验证通过", state.accessGranted, miniW, green, colors);
                        statTile(ui, "stat.alarm", "报警", state.alarms, miniW, red, colors);
                        statTile(ui, "stat.object", "物体触发", state.objectDetections, miniW, rgb(225, 157, 48), colors);
                        statTile(ui, "stat.mode", "昼夜切换", state.modeChanges, miniW, rgb(111, 128, 190), colors);
                    }).build();
                }).build();

                const float authH = std::max(150.0f, lowerH - statsH - 10.0f);
                ui.stack("auth").size(rightW, authH).content([&] {
                    ui.rect("auth.bg").fill().color(colors.panel).radius(8).border(1, colors.border).build();
                    ui.column("auth.body").position(18, 12).size(rightW - 36, authH - 24).gap(8).content([&] {
                    label(ui, "auth.title", "夜间安全验证", rightW - 36, 27, 16, colors.text, false, 750);
                    ui.stack("authStatus").size(rightW - 36, 50).content([&] {
                        const core::Color authColor = state.device.auth == smart::AuthState::Alarm ? red :
                            state.device.auth == smart::AuthState::Granted ? green : blue;
                        ui.rect("authStatus.bg").fill().color(colors.tileSoft).radius(7).build();
                        label(ui, "authStatus.label", authText(state.device.auth), rightW - 68, 50, 18, authColor, true, 750);
                    }).build();
                    if (showPassword) {
                        label(ui, "password.label", "输入密码", rightW - 36, 22, 13, colors.muted);
                        components::input(ui, "password").size(rightW - 36, 42).value(state.password).placeholder("最多 15 个字符")
                            .theme(colors.controls).onChange([](const std::string& v) { model.setPassword(v); }).onEnter([] { model.sendPassword(); }).build();
                        components::button(ui, "sendPassword").size(rightW - 36, 42).text("提交密码").icon(0xF1D8)
                            .fontSize(14).radius(7).disabled(state.password.empty() || !state.connected)
                            .onClick([] { model.sendPassword(); }).build();
                    } else {
                        label(ui, "auth.note", state.device.ambient == smart::AmbientMode::Night ?
                            "检测到物体并等待认证时开放输入" : "白天模式无需密码验证", rightW - 36, 42, 12, colors.muted, true);
                    }
                }).build();
                }).build();
            }).build();
        }).build();
    }).build();
}

} // namespace app

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    core::platform::repairCurrentWorkingDirectory();
    prepareEmbeddedAssets();
    if (glfwInit() != GLFW_TRUE) return 1;
    core::render::initializeRenderBackendLoader();
    core::window::Handle window = core::window::createWindow({app::initialWindowWidth(), app::initialWindowHeight(),
        app::windowTitle(), true, true, false, nullptr, core::render::windowRenderApi()});
    if (!window) {
        glfwTerminate();
        return 1;
    }
    std::unique_ptr<core::render::RenderBackend> renderer = core::render::createRenderBackend(window);
    if (!renderer || !renderer->initialize() || !app::initialize(window)) {
        core::window::destroyWindow(window);
        glfwTerminate();
        return 2;
    }

    GLFWwindow* glfwWindow = static_cast<GLFWwindow*>(window);
    glfwSetWindowSizeLimits(glfwWindow, 1120, 780, GLFW_DONT_CARE, GLFW_DONT_CARE);
    auto lastFrame = Clock::now();
    auto lastTick = lastFrame;
    while (!glfwWindowShouldClose(glfwWindow)) {
        glfwWaitEventsTimeout(0.10);
        const auto now = Clock::now();
        if (now - lastTick >= std::chrono::milliseconds(250)) { model.tick(); lastTick = now; }
        int width = 0, height = 0;
        int windowWidth = 0, windowHeight = 0;
        float contentScaleX = 1.0f, contentScaleY = 1.0f;
        glfwGetFramebufferSize(glfwWindow, &width, &height);
        glfwGetWindowSize(glfwWindow, &windowWidth, &windowHeight);
        glfwGetWindowContentScale(glfwWindow, &contentScaleX, &contentScaleY);
        const float scaleX = windowWidth > 0 ? static_cast<float>(width) / static_cast<float>(windowWidth) : 1.0f;
        const float dpiScale = std::clamp((contentScaleX + contentScaleY) * 0.5f, 0.5f, 4.0f);
        const float pointerScale = std::clamp(scaleX, 0.5f, 4.0f);
        const float delta = std::chrono::duration<float>(now - lastFrame).count();
        lastFrame = now;
        renderer->makeCurrent();
        if (app::update(window, delta, width, height, dpiScale, pointerScale)) {
            renderer->beginFrame({window, core::window::nativeWindowInfo(window), width, height, dpiScale});
            core::render::ScopedRenderBackend active(*renderer);
            app::render(width, height, dpiScale);
            renderer->present();
        }
    }
    renderer->makeCurrent();
    app::releaseGraphicsResources();
    app::shutdown();
    renderer.reset();
    core::window::destroyWindow(window);
    glfwTerminate();
    return 0;
}
