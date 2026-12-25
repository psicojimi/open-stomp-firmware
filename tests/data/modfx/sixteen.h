/* Sixteen knobs (ABI 3): each weighs in the output, so one that arrives in another's place is heard (tests/modfx_check.py) */
#pragma once
#include "os/osfx.h"
struct Sixteen : os::Effect<Sixteen> {
    static constexpr os::Info info = os::Info{"Sixteen", os::Kind::Drive}.id("test.sixteen").author("test");
    os::Knob k[16] = {{"K1", 0.0f, 1.0f, 0.10f}, {"K2", 0.0f, 1.0f, 0.15f}, {"K3", 0.0f, 1.0f, 0.20f}, {"K4", 0.0f, 1.0f, 0.25f},
                      {"K5", 0.0f, 1.0f, 0.30f}, {"K6", 0.0f, 1.0f, 0.35f}, {"K7", 0.0f, 1.0f, 0.40f}, {"K8", 0.0f, 1.0f, 0.45f},
                      {"K9", 0.0f, 1.0f, 0.50f}, {"K10", 0.0f, 1.0f, 0.55f}, {"K11", 0.0f, 1.0f, 0.60f}, {"K12", 0.0f, 1.0f, 0.65f},
                      {"K13", 0.0f, 1.0f, 0.70f}, {"K14", 0.0f, 1.0f, 0.75f}, {"K15", 0.0f, 1.0f, 0.80f}, {"K16", 0.0f, 1.0f, 0.85f}};
    float g = 0.0f;
    void knobs_changed()
    {
        g = 0.0f;
        for (int i = 0; i < 16; i++) g += k[i].value() * (float)((i * 7) % 16 + 1) * (1.0f / 136.0f);
    }
    float sample(float x) { return x * g; }
};
OS_EFFECT(Sixteen)
