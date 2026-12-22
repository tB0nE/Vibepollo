#include "src/platform/windows/display_helper_v2/desktop_primary_guard.h"

#include <gtest/gtest.h>

#include <map>
#include <string>
#include <vector>

namespace {
  using namespace display_helper::v2;

  /// A desktop whose primary sits at (0,0), as Windows keeps it.
  struct FakeDesktop {
    std::map<std::string, display_device::Point> origins;
    std::string primary;
    bool primary_fails = false;
    std::string origin_fails;
    std::vector<std::string> calls;

    display_device::EnumeratedDeviceList devices() const {
      display_device::EnumeratedDeviceList list;
      for (const auto &[id, origin] : origins) {
        display_device::EnumeratedDevice device;
        device.m_device_id = id;
        device.m_info = display_device::EnumeratedDevice::Info {};
        device.m_info->m_origin_point = origin;
        device.m_info->m_primary = id == primary;
        list.push_back(device);
      }
      display_device::EnumeratedDevice inactive;
      inactive.m_device_id = "inactive";
      list.push_back(inactive);
      return list;
    }

    primary_guard::ops_t ops() {
      return {
        .enumerate = [this]() {
          return devices();
        },
        .set_primary = [this](const std::string &id) {
          calls.push_back("primary " + id);
          if (primary_fails) return false;
          // Windows moves every display so the new primary is at the origin.
          const auto shift = origins.at(id);
          for (auto &[_, origin] : origins) {
            origin = {origin.m_x - shift.m_x, origin.m_y - shift.m_y};
          }
          primary = id;
          return true;
        },
        .set_origin = [this](const std::string &id, const display_device::Point &origin) {
          calls.push_back("origin " + id);
          if (id == origin_fails) return false;
          origins[id] = origin;
          return true;
        },
      };
    }
  };

  // 2026-12-16: SetDisplayConfig failed while a virtual display arrived; Windows
  // rebuilt the topology and made the HDR secondary primary.
  FakeDesktop incident() {
    FakeDesktop desktop;
    desktop.origins = {{"hdr", {0, 0}}, {"sdr", {2560, 360}}, {"virtual", {2560, 1440}}};
    desktop.primary = "hdr";
    return desktop;
  }

  const primary_guard::desktop_t user_layout {
    .primary = "sdr",
    .origins = {{"hdr", {-2560, 0}}, {"sdr", {0, 0}}},
  };
}  // namespace

TEST(DisplayHelperV2PrimaryGuard, RecordsOnlyActiveDisplays) {
  auto desktop = incident();
  const auto recorded = primary_guard::from_devices(desktop.devices());
  EXPECT_EQ(recorded.primary, "hdr");
  EXPECT_EQ(recorded.origins.size(), 3u);
  EXPECT_FALSE(recorded.origins.contains("inactive"));
}

TEST(DisplayHelperV2PrimaryGuard, PutsBackTheUsersPrimaryAndLayout) {
  auto desktop = incident();
  const auto result = primary_guard::restore(user_layout, desktop.ops());
  EXPECT_TRUE(result.moved);
  EXPECT_EQ(result.moved_to, "hdr");
  EXPECT_TRUE(result.primary_restored);
  EXPECT_EQ(desktop.primary, "sdr");
  EXPECT_EQ(desktop.origins.at("sdr").m_x, 0);
  EXPECT_EQ(desktop.origins.at("hdr").m_x, -2560);
  EXPECT_EQ(desktop.origins.at("hdr").m_y, 0);
  EXPECT_EQ(result.origins_restored, 1);
  // The new virtual display wasn't in the user's layout; the helper places it.
  EXPECT_EQ(desktop.calls, (std::vector<std::string> {"primary sdr", "origin hdr"}));
}

TEST(DisplayHelperV2PrimaryGuard, LeavesAnUnmovedPrimaryAlone) {
  FakeDesktop desktop;
  desktop.origins = {{"hdr", {-2560, 0}}, {"sdr", {0, 0}}, {"virtual", {1920, 0}}};
  desktop.primary = "sdr";
  const auto result = primary_guard::restore(user_layout, desktop.ops());
  EXPECT_FALSE(result.moved);
  EXPECT_TRUE(desktop.calls.empty());
}

TEST(DisplayHelperV2PrimaryGuard, AcceptsWindowsChoiceWhenThePrimaryIsGone) {
  FakeDesktop desktop;
  desktop.origins = {{"hdr", {0, 0}}, {"virtual", {2560, 0}}};
  desktop.primary = "hdr";
  const auto result = primary_guard::restore(user_layout, desktop.ops());
  EXPECT_FALSE(result.moved);
  EXPECT_TRUE(desktop.calls.empty());
}

TEST(DisplayHelperV2PrimaryGuard, StopsWhenThePrimaryCannotBeSet) {
  auto desktop = incident();
  desktop.primary_fails = true;
  const auto result = primary_guard::restore(user_layout, desktop.ops());
  EXPECT_TRUE(result.moved);
  EXPECT_FALSE(result.primary_restored);
  EXPECT_EQ(desktop.calls, (std::vector<std::string> {"primary sdr"}));
}

TEST(DisplayHelperV2PrimaryGuard, CountsAnOriginItCannotRestore) {
  auto desktop = incident();
  desktop.origin_fails = "hdr";
  const auto result = primary_guard::restore(user_layout, desktop.ops());
  EXPECT_TRUE(result.primary_restored);
  EXPECT_EQ(result.origins_restored, 0);
  EXPECT_EQ(result.origins_failed, 1);
}

TEST(DisplayHelperV2PrimaryGuard, DoesNothingWithoutARecordedPrimary) {
  auto desktop = incident();
  const auto result = primary_guard::restore({}, desktop.ops());
  EXPECT_FALSE(result.moved);
  EXPECT_TRUE(desktop.calls.empty());
}
