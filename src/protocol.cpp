#include "protocol.h"

#include <algorithm>
#include <cctype>
#include <regex>

namespace smart {
namespace {

std::string trim(std::string value) {
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.pop_back();
    const auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char c) { return std::isspace(c); });
    value.erase(value.begin(), first);
    return value;
}

bool contains(const std::string& value, const char* needle) {
    return value.find(needle) != std::string::npos;
}

bool readNumber(const std::string& line, const char* label, std::uint32_t& value) {
    const std::regex pattern(std::string(label) + R"(\s*=\s*(\d+))");
    std::smatch match;
    if (!std::regex_search(line, match, pattern)) return false;
    value = static_cast<std::uint32_t>(std::stoul(match[1].str()));
    return true;
}

} // namespace

ParseResult parseProtocolLine(const std::string& rawLine, const DeviceState& previous) {
    ParseResult result;
    result.state = previous;
    const std::string line = trim(rawLine);
    if (line.empty()) return result;

    if (line == "NIGHT MODE, OBJECT DETECTED.") {
        result.recognized = true;
        result.state.ambient = AmbientMode::Night;
        result.state.object = ObjectState::Present;
        result.state.auth = AuthState::Waiting;
        result.state.eventText = line;
        return result;
    }

    const bool day = line.rfind("DAY MODE", 0) == 0;
    const bool night = line.rfind("NIGHT MODE", 0) == 0;
    if (day || night) {
        result.recognized = true;
        result.statusReport = true;
        result.state.ambient = day ? AmbientMode::Day : AmbientMode::Night;
        result.state.eventText = line;

        if (contains(line, "NO OBJECT") || contains(line, "OBJECT TEMPORARILY LOST")) {
            result.state.object = ObjectState::Absent;
            result.state.hasDistance = false;
        } else if (contains(line, "OBJECT DETECTED") || contains(line, "WAITING FOR PASSWORD") ||
                   contains(line, "ACCESS GRANTED") || contains(line, "ALARM ACTIVE")) {
            result.state.object = ObjectState::Present;
        }

        std::uint32_t number = 0;
        result.state.hasDistance = readNumber(line, "DISTANCE", number);
        if (result.state.hasDistance) result.state.distanceMm = number;
        result.state.hasLightAdc = readNumber(line, "LIGHT ADC", number);
        if (result.state.hasLightAdc) result.state.lightAdc = number;

        if (contains(line, "WAITING FOR PASSWORD") || contains(line, "PASSWORD PAGE HELD")) {
            result.state.auth = AuthState::Waiting;
        } else if (contains(line, "ACCESS GRANTED")) {
            result.state.auth = AuthState::Granted;
        } else if (contains(line, "ALARM ACTIVE")) {
            result.state.auth = AuthState::Alarm;
        } else if (day || contains(line, "NO OBJECT")) {
            result.state.auth = AuthState::None;
        }
        return result;
    }

    static const char* knownEvents[] = {
        "SMART SYSTEM STARTED.", "ENTER PASSWORD AND PRESS ENTER OR #.",
        "PASSWORD CORRECT.", "PASSWORD ERROR.", "ONE ATTEMPT REMAINS.",
        "PASSWORD ERROR TWICE.", "ACCESS GRANTED.", "ALARM ACTIVE.", "ENTER PASSWORD AGAIN."
    };
    for (const char* event : knownEvents) {
        if (line == event) {
            result.recognized = true;
            result.state.eventText = line;
            if (line == "PASSWORD CORRECT." || line == "ACCESS GRANTED.") result.state.auth = AuthState::Granted;
            if (line == "PASSWORD ERROR TWICE." || line == "ALARM ACTIVE.") result.state.auth = AuthState::Alarm;
            return result;
        }
    }
    return result;
}

} // namespace smart
