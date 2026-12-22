#pragma once
#include "src/display_plan.h"

namespace platf::dxgi {
  // Native capture may replace composition only when one output fills the
  // entire planned frame. The encoder can still scale that output normally.
  inline std::optional<std::size_t> single_output_capture_index(const display_plan::plan_t &plan) {
    std::optional<std::size_t> selected;
    for (std::size_t i = 0; i < plan.screens.size(); ++i) {
      const auto &screen = plan.screens[i];
      if (!screen.enabled) continue;
      if (selected || screen.frame_x != 0 || screen.frame_y != 0 ||
          screen.frame_w <= 0 || screen.frame_h <= 0 ||
          screen.frame_w != plan.frame_width || screen.frame_h != plan.frame_height) return std::nullopt;
      selected = i;
    }
    return selected;
  }
}
