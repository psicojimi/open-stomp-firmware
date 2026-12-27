/* View EQ: an example of an EQ that declares its curve (sdk/README.md, "Views"). License: GPL-3.0 */
#pragma once
#include "os/osfx.h"

struct ViewEq : os::Effect<ViewEq> {
    static constexpr os::Info info = os::Info{"View EQ", os::Kind::Eq}.id("os.view-eq").author("Open Stomp");
    os::Knob low{"Low", -12.0f, 12.0f, 3.0f, os::Unit::dB};
    os::Knob mid{"Mid", -12.0f, 12.0f, -4.0f, os::Unit::dB};
    os::Knob mid_f{"Mid Freq", 200.0f, 5000.0f, 800.0f, os::Unit::Hz, os::Taper::Log};
    os::Knob high{"High", -12.0f, 12.0f, 2.0f, os::Unit::dB};
    os::Biquad bq[3];

    void reset() { for (auto &b : bq) b.reset(); }
    void knobs_changed()
    {
        bq[0].low_shelf(120.0f, low, fs());
        bq[1].peak(mid_f, 0.8f, mid, fs());
        bq[2].high_shelf(4000.0f, high, fs());
    }
    float sample(float x) { for (auto &b : bq) x = b.tick(x); return x; }
};
OS_EFFECT(ViewEq)

OS_VIEW(os::View::eq()
            .low_shelf(120.0f, os::from("Low"))
            .peak(os::from("Mid Freq"), 0.8f, os::from("Mid"))
            .high_shelf(4000.0f, os::from("High")));
