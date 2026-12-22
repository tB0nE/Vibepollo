#pragma once

#include <display_device/types.h>

#include <functional>
#include <map>
#include <string>

namespace display_helper::v2::primary_guard {
  /// The Windows primary and each active display's origin, before an apply.
  struct desktop_t {
    std::string primary;
    std::map<std::string, display_device::Point> origins;
  };

  desktop_t from_devices(const display_device::EnumeratedDeviceList &devices);

  struct ops_t {
    std::function<display_device::EnumeratedDeviceList()> enumerate;
    std::function<bool(const std::string &)> set_primary;
    std::function<bool(const std::string &, const display_device::Point &)> set_origin;
  };

  struct result_t {
    bool moved = false;  ///< The primary had moved to another display that's still active.
    std::string moved_to;
    bool primary_restored = false;
    int origins_restored = 0;
    int origins_failed = 0;
  };

  /// After an apply that wasn't asked to change the primary: when Windows moved
  /// the primary off a display that is still active (its topology fallback can
  /// rebuild the desktop from its own database), make that display primary
  /// again and put the displays that were active before back at their origins.
  result_t restore(const desktop_t &before, const ops_t &ops);
}  // namespace display_helper::v2::primary_guard
