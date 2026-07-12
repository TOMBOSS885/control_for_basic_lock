#pragma once

#include <cstdint>
#include <string>

namespace smart {

enum class AmbientMode { Unknown, Day, Night };
enum class ObjectState { Unknown, Absent, Present };
enum class AuthState { None, Waiting, Granted, Alarm };

struct DeviceState {
    AmbientMode ambient = AmbientMode::Unknown;
    ObjectState object = ObjectState::Unknown;
    AuthState auth = AuthState::None;
    bool hasDistance = false;
    std::uint32_t distanceMm = 0;
    bool hasLightAdc = false;
    std::uint32_t lightAdc = 0;
    std::string eventText;
};

struct ParseResult {
    bool recognized = false;
    bool statusReport = false;
    DeviceState state;
};

ParseResult parseProtocolLine(const std::string& line, const DeviceState& previous = {});

} // namespace smart

