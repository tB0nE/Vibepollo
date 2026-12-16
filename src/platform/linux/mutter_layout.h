/**
 * @file src/platform/linux/mutter_layout.h
 * @brief Keeps the user's GNOME monitor arrangement when Nightfall's virtual monitors change.
 *
 * Mutter lays a monitor set it has no stored configuration for out in one row. Adding or
 * removing a virtual monitor makes such a set, so without help the desktop arrangement the
 * user made in GNOME Displays is lost on every change (Nightfall #126). The host remembers
 * where each monitor stood before it changes the virtual monitors and puts them back after.
 * Pure layout logic; muttergrab.cpp reads and applies the monitors.
 */
#pragma once

#include <algorithm>
#include <climits>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace platf::mutter_layout {
  using position_t = std::pair<int, int>;

  /// A monitor in Mutter's logical layout. `slot` is a virtual monitor's 1-based place in the
  /// session; it outlives the connector name, which Mutter reuses.
  struct monitor_t {
    std::string connector;
    int x = 0, y = 0, width = 0, height = 0;
    int slot = 0;  ///< 0 for a physical monitor.
  };

  /// Where monitors last stood while virtual monitors were present.
  struct memory_t {
    std::map<std::string, position_t> physical;
    std::map<int, position_t> slots;
  };

  /**
   * How far the physical monitors in `monitors` moved since `memory`, when they all moved
   * together (one physical monitor present in both is enough); nothing when they moved
   * relative to each other or none is in both.
   */
  inline std::optional<position_t> physical_offset(const memory_t &memory, const std::vector<monitor_t> &monitors) {
    std::optional<position_t> offset;
    for (const auto &m : monitors) {
      if (m.slot > 0) {
        continue;
      }
      const auto it = memory.physical.find(m.connector);
      if (it == memory.physical.end()) {
        continue;
      }
      const position_t delta {m.x - it->second.first, m.y - it->second.second};
      if (offset && *offset != delta) {
        return std::nullopt;
      }
      offset = delta;
    }
    return offset;
  }

  /**
   * Records an arrangement that includes virtual monitors. One without any says nothing about
   * where virtual monitors go, and Mutter's own row after they were removed mustn't overwrite
   * the user's arrangement. Slots missing now keep their last position, for when they return,
   * moved with the physical monitors so every position shares one origin; when the physical
   * monitors were rearranged, their old places no longer mean anything and are dropped.
   */
  inline void remember(memory_t &memory, const std::vector<monitor_t> &monitors) {
    const bool has_virtual = std::any_of(monitors.begin(), monitors.end(), [](const auto &m) {
      return m.slot > 0;
    });
    if (!has_virtual) {
      return;
    }
    const auto offset = physical_offset(memory, monitors);
    std::map<int, position_t> slots;
    if (offset) {
      for (const auto &[slot, at] : memory.slots) {
        slots[slot] = {at.first + offset->first, at.second + offset->second};
      }
    }
    memory.physical.clear();
    for (const auto &m : monitors) {
      if (m.slot > 0) {
        slots[m.slot] = {m.x, m.y};
      } else {
        memory.physical[m.connector] = {m.x, m.y};
      }
    }
    memory.slots = std::move(slots);
  }

  namespace detail {
    inline bool overlap(const monitor_t &a, const monitor_t &b) {
      return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
    }

    /// Mutter's rule: monitors touch along an edge (corners don't count).
    inline bool adjacent(const monitor_t &a, const monitor_t &b) {
      const bool side = (a.x + a.width == b.x || b.x + b.width == a.x) && a.y < b.y + b.height && b.y < a.y + a.height;
      const bool stacked = (a.y + a.height == b.y || b.y + b.height == a.y) && a.x < b.x + b.width && b.x < a.x + a.width;
      return side || stacked;
    }
  }  // namespace detail

  /**
   * Whether Mutter would accept the arrangement: no overlaps, every monitor joined to the others
   * by shared edges, and the top-left corner of the whole at 0,0.
   */
  inline bool valid(const std::vector<monitor_t> &monitors) {
    if (monitors.empty()) {
      return false;
    }
    int min_x = INT_MAX, min_y = INT_MAX;
    for (std::size_t i = 0; i < monitors.size(); ++i) {
      min_x = std::min(min_x, monitors[i].x);
      min_y = std::min(min_y, monitors[i].y);
      for (std::size_t j = i + 1; j < monitors.size(); ++j) {
        if (detail::overlap(monitors[i], monitors[j])) {
          return false;
        }
      }
    }
    if (min_x != 0 || min_y != 0) {
      return false;
    }
    std::vector<bool> reached(monitors.size(), false);
    std::vector<std::size_t> pending {0};
    reached[0] = true;
    while (!pending.empty()) {
      const auto i = pending.back();
      pending.pop_back();
      for (std::size_t j = 0; j < monitors.size(); ++j) {
        if (!reached[j] && detail::adjacent(monitors[i], monitors[j])) {
          reached[j] = true;
          pending.push_back(j);
        }
      }
    }
    return std::all_of(reached.begin(), reached.end(), [](bool r) {
      return r;
    });
  }

  /**
   * The remembered arrangement for the current monitors, moved so it starts at 0,0, or nothing
   * when it doesn't apply: the physical monitors moved relative to each other since (the user
   * rearranged them), there's no physical monitor to anchor it, or the result isn't valid().
   *
   * @param current Every monitor as Mutter has it now; virtual ones carry their slot.
   * @param planned Where a slot with no remembered position goes, in current coordinates.
   */
  inline std::optional<std::vector<monitor_t>> restore(const memory_t &memory, std::vector<monitor_t> current, const std::map<int, position_t> &planned) {
    // The physical monitors anchor it. If they moved relative to each other, the user
    // rearranged the desk and the old places no longer apply.
    const auto offset = physical_offset(memory, current);
    if (!offset) {
      return std::nullopt;
    }
    const auto [dx, dy] = *offset;
    bool used_memory = false;
    for (auto &m : current) {
      if (m.slot == 0) {
        continue;
      }
      if (const auto it = memory.slots.find(m.slot); it != memory.slots.end()) {
        m.x = it->second.first + dx;
        m.y = it->second.second + dy;
        used_memory = true;
      } else if (const auto plan = planned.find(m.slot); plan != planned.end()) {
        m.x = plan->second.first;
        m.y = plan->second.second;
      }
    }
    if (!used_memory) {
      return std::nullopt;
    }
    int min_x = INT_MAX, min_y = INT_MAX;
    for (const auto &m : current) {
      min_x = std::min(min_x, m.x);
      min_y = std::min(min_y, m.y);
    }
    for (auto &m : current) {
      m.x -= min_x;
      m.y -= min_y;
    }
    if (!valid(current)) {
      return std::nullopt;
    }
    return current;
  }
}  // namespace platf::mutter_layout
