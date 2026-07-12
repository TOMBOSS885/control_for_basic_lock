#include "protocol.h"

#include <cassert>
#include <iostream>

using namespace smart;

int main() {
    DeviceState state;
    auto prompt = parseProtocolLine("NIGHT MODE, OBJECT DETECTED.", state);
    assert(prompt.recognized && !prompt.statusReport);
    assert(prompt.state.auth == AuthState::Waiting && prompt.state.object == ObjectState::Present);

    auto parsed = parseProtocolLine("DAY MODE, OBJECT DETECTED, DISTANCE = 236 mm, LIGHT ADC = 3012", state);
    assert(parsed.recognized && parsed.statusReport);
    assert(parsed.state.ambient == AmbientMode::Day && parsed.state.object == ObjectState::Present);
    assert(parsed.state.hasDistance && parsed.state.distanceMm == 236);
    assert(parsed.state.hasLightAdc && parsed.state.lightAdc == 3012);

    state = parsed.state;
    parsed = parseProtocolLine("NIGHT MODE, WAITING FOR PASSWORD, DISTANCE = 88 mm", state);
    assert(parsed.state.ambient == AmbientMode::Night && parsed.state.auth == AuthState::Waiting);
    assert(parsed.state.object == ObjectState::Present && parsed.state.distanceMm == 88);

    parsed = parseProtocolLine("NIGHT MODE, PASSWORD PAGE HELD, OBJECT TEMPORARILY LOST", parsed.state);
    assert(parsed.state.auth == AuthState::Waiting && parsed.state.object == ObjectState::Absent);
    assert(!parsed.state.hasDistance);

    parsed = parseProtocolLine("NIGHT MODE, ALARM ACTIVE, PASSWORD FAILED TWICE", parsed.state);
    assert(parsed.state.auth == AuthState::Alarm);
    assert(parsed.state.object == ObjectState::Present);

    parsed = parseProtocolLine("unrelated bluetooth data", parsed.state);
    assert(!parsed.recognized && !parsed.statusReport);
    std::cout << "All protocol adaptation tests passed.\n";
}
