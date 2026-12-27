/* View Mic: an example of an effect that declares a microphone view (sdk/README.md, "Views"): a crude mic-placement
 * tone, darker off centre and thinner far away. License: GPL-3.0 */
#pragma once
#include "os/osfx.h"

struct ViewMic : os::Effect<ViewMic> {
    static constexpr os::Info info = os::Info{"View Mic", os::Kind::Amp}.id("os.view-mic").author("Open Stomp");
    os::Knob x{"X", -1.0f, 1.0f, 0.0f, os::Unit::Percent};
    os::Knob y{"Y", -1.0f, 1.0f, 0.0f, os::Unit::Percent};
    os::Knob z{"Z", -1.0f, 1.0f, 0.0f, os::Unit::Percent};
    os::Knob tilt{"Tilt", 0.0f, 45.0f, 0.0f};
    os::Biquad dark, body;

    void reset() { dark.reset(); body.reset(); }
    void knobs_changed()
    {
        const float off = os::clamp(os::abs(x) + os::abs(y), 0.0f, 1.0f);
        dark.high_shelf(3500.0f, -9.0f * off - tilt * 0.1f, fs());
        body.low_shelf(200.0f, -4.0f * z, fs());
    }
    float sample(float in) { return body.tick(dark.tick(in)); }
};
OS_EFFECT(ViewMic)

OS_VIEW(os::View::microphone().x("X").y("Y").z("Z").tilt("Tilt"));
