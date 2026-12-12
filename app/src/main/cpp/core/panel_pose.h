#pragma once

#include <algorithm>
#include <cmath>

namespace aimbuddy {

// Screen coordinates, y down. Keep the projected panel inside its original bounds.
struct PanelPose {
    float cx = 0, cy = 0, a = 1, b = 0, perspective = 0;

    bool active() const { return b != 0 || perspective != 0; }

    static PanelPose fit(float cx, float cy, float w, float h, float roll, float pitch) {
        if (w <= 0 || h <= 0 || !std::isfinite(roll) || !std::isfinite(pitch)) return {};
        const float radians = -std::clamp(roll, -40.f, 40.f) * 0.20f * 0.017453293f;
        const float taper = std::clamp(pitch, -60.f, 60.f) * 0.001f;
        const float c = std::cos(radians), s = std::sin(radians);
        const float fit = (1 - std::abs(taper)) / (c + std::abs(s) * std::max(w / h, h / w));
        return {cx, cy, c * fit, s * fit, 2 * taper / h};
    }

    // Undo the homogeneous divide used in the GLES vertex shader before ImGui hit testing.
    bool unproject(float& x, float& y) const {
        const float u = x - cx, v = y - cy;
        const float t = a * v - b * u;
        const float d = a * a + b * b - perspective * t;
        if (d <= 1e-5f) return false;
        x = cx + (a * u + b * v) / d;
        y = cy + t / d;
        return true;
    }
};

} // namespace aimbuddy
