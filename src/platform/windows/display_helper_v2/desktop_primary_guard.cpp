#include "src/platform/windows/display_helper_v2/desktop_primary_guard.h"

namespace display_helper::v2::primary_guard {
  desktop_t from_devices(const display_device::EnumeratedDeviceList &devices) {
    desktop_t desktop;
    for (const auto &device : devices) {
      if (!device.m_info || device.m_device_id.empty()) {
        continue;
      }
      desktop.origins[device.m_device_id] = device.m_info->m_origin_point;
      if (device.m_info->m_primary) {
        desktop.primary = device.m_device_id;
      }
    }
    return desktop;
  }

  result_t restore(const desktop_t &before, const ops_t &ops) {
    result_t result;
    if (before.primary.empty() || !ops.enumerate) {
      return result;
    }
    auto after = from_devices(ops.enumerate());
    // Gone: Windows had to pick another primary. Unknown: nothing to compare.
    if (after.primary.empty() || after.primary == before.primary || !after.origins.contains(before.primary)) {
      return result;
    }
    result.moved = true;
    result.moved_to = after.primary;
    if (!ops.set_primary || !ops.set_primary(before.primary)) {
      return result;
    }
    result.primary_restored = true;
    if (!ops.set_origin) {
      return result;
    }
    // Setting the primary shifts every origin; compare with what is there now.
    after = from_devices(ops.enumerate());
    for (const auto &[id, origin] : before.origins) {
      if (id == before.primary) {
        continue;
      }
      const auto now = after.origins.find(id);
      if (now == after.origins.end() || (now->second.m_x == origin.m_x && now->second.m_y == origin.m_y)) {
        continue;
      }
      if (ops.set_origin(id, origin)) {
        ++result.origins_restored;
      } else {
        ++result.origins_failed;
      }
    }
    return result;
  }
}  // namespace display_helper::v2::primary_guard
