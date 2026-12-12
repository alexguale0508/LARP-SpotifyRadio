#include <cassert>
#include <cmath>
#include <cstdio>
#include "../src/spatial-radio/PersonalRadio.h"

using namespace spotify_radio;

static bool closeTo(float a, float b) { return std::abs(a - b) < 0.0001f; }

static void verifyHeadgear() {
    PersonalRadio radio;
    PersonalRadioInput state{};
    state.eligible = state.nativeOnFoot = true;
    state.now = 1000;
    state.selected = true;
    for (int i = 0; i < 30; ++i) {
        state.now += 50;
        radio.step(state);
    }
    assert(radio.current() == FootMode::Off); // Leaving a tuned car is not a new headset tune.
    state.selected = false;
    for (int i = 0; i < 10; ++i) radio.step(state);
    state.selected = state.retuning = true;
    for (int i = 0; i < 10; ++i) radio.step(state);
    assert(radio.current() == FootMode::Off);
    state.retuning = false;
    for (int i = 0; i < 3; ++i) radio.step(state);
    const auto stereo = radio.gain({100, 0, 0}, {}, {}, 35);
    assert(radio.current() == FootMode::Headgear && stereo.left == 1 && stereo.right == 1);
    state.selected = false;
    radio.step(state);
    assert(radio.current() == FootMode::Off);

    state.nativeOnFoot = false; // Explicit fallback when only the ped/seat checks are available.
    state.shortcut = FootMode::Headgear;
    radio.step(state);
    assert(radio.current() == FootMode::Headgear);
    state.eligible = false;
    radio.step(state);
    assert(radio.current() == FootMode::Off);
}

static void verifyPortable() {
    PersonalRadio radio;
    PersonalRadioInput state{};
    state.eligible = state.nativeOnFoot = state.tunerIdle = true;
    state.now = 1000;
    assert(!radio.step(state));
    state.hints.station = PortableStation::Ours;
    state.hints.prompt = PowerPrompt::TurnOff;
    state.hints.volume = 30;
    state.now = 1900;
    assert(!radio.step(state));
    state.now = 2540;
    assert(!radio.step(state));
    state.now = 2550;
    assert(radio.step(state));
    radio.place({10, 0, 0});
    assert(radio.current() == FootMode::Portable && radio.portableVolume() == 30);
    auto gain = radio.gain({}, {}, {1,0,0}, 35);
    const auto full = spatialGain({10,0,0}, {}, {}, {1,0,0}, false, true, 35);
    assert(gain.left == full.left && closeTo(gain.right, full.right * 0.3f));
    for (const unsigned level : {60u, 100u}) {
        state.hints.volume = level;
        assert(!radio.step(state));
        gain = radio.gain({}, {}, {1,0,0}, 35);
        assert(closeTo(gain.right, full.right * level / 100.0f));
    }
    assert(radio.gain({44.9f, 0, 0}, {}, {1,0,0}, 35).right > 0);
    assert(radio.gain({45, 0, 0}, {}, {1,0,0}, 35).right == 0);

    state.paused = true;
    state.hints.station = PortableStation::Other;
    radio.step(state);
    assert(radio.current() == FootMode::Portable); // Pause does not retune the radio.
    state.paused = false;
    state.hints.station = PortableStation::Ours;
    state.hints.labelAt = 1000;
    state.powerButton = true;
    radio.step(state);
    assert(radio.current() == FootMode::Portable); // Stale menu cannot authorize a power-button fallback.
    state.powerButton = false;
    radio.step(state);
    state.powerButton = true;
    state.hints.labelAt = 2510;
    radio.step(state);
    assert(radio.current() == FootMode::Portable); // A recent layout alone is insufficient.
    state.hints.promptAt = 2510;
    radio.step(state);
    assert(radio.current() == FootMode::Off);
    state.powerButton = false;
    state.hints.prompt = PowerPrompt::TurnOn;
    state.hints.styleOff = true;
    radio.step(state);
    state.hints.prompt = PowerPrompt::TurnOff;
    state.hints.styleOff = false;
    assert(!radio.step(state)); // Power-on resumes at the old anchor.
    assert(radio.current() == FootMode::Portable);
    gain = radio.gain({}, {}, {1,0,0}, 35);
    assert(closeTo(gain.right, full.right));
    state.hints.station = PortableStation::Other;
    radio.step(state);
    assert(radio.current() == FootMode::Off);

    // Unavailable/surpassing position samples cannot create a source.
    state.shortcut = FootMode::Portable;
    assert(radio.step(state));
    radio.place({NAN, 0, 0});
    assert(radio.gain({}, {}, {1,0,0}, 35).right == 0);
    radio.place({10, 0, 0});
    assert(closeTo(radio.gain({}, {}, {1,0,0}, 35).right, full.right));
    state.eligible = false;
    radio.step(state);
    assert(radio.current() == FootMode::Off);
}

static void verifyTransport() {
    PersonalTransport transport;
    transport.step(false, true, true);
    assert(transport.current() == DeviceTransport::Idle);
    transport.step(true, false, false);
    assert(transport.current() == DeviceTransport::Listening);
    transport.step(false, false, false);
    assert(transport.current() == DeviceTransport::Stopped);
    transport.step(false, true, true);
    transport.step(false, true, true);
    assert(transport.current() == DeviceTransport::Listening);
    transport.step(false, false, false);
    assert(transport.current() == DeviceTransport::Idle);
    transport.step(true, false, false);
    transport.step(false, true, true);
    assert(transport.current() == DeviceTransport::Listening); // Continuous transfer.
    transport.step(false, false, false);
    assert(transport.current() == DeviceTransport::Idle);
    assert(deviceTransportMode(deviceTransportWord(1234, DeviceTransport::Stopped)) == DeviceTransport::Stopped);
}

int main() {
    assert(portablePrompt("Turn On").power == PowerPrompt::TurnOn);
    assert(portablePrompt("APAGAR").power == PowerPrompt::TurnOff);
    assert(portablePrompt("VOLUME (HIGH)").volume == 100);
    assert(portablePrompt("Volume (Medium)").volume == 60);
    assert(portablePrompt("Volumen: Bajo").volume == 30);
    assert(portablePrompt("Volume (unknown)").volume == 0);
    verifyHeadgear();
    verifyPortable();
    verifyTransport();
    std::puts("Personal radio PASS: headgear, portable tuning, power, volume, distance, inactive prompts and vehicle handoff.");
}
