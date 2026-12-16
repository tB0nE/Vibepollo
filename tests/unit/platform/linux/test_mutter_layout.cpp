#include <gtest/gtest.h>
#include <src/platform/linux/mutter_layout.h>

namespace {
  using platf::mutter_layout::monitor_t;
  namespace layout = platf::mutter_layout;

  const monitor_t *find(const std::vector<monitor_t> &monitors, const std::string &name) {
    for (const auto &m : monitors) {
      if (m.connector == name) {
        return &m;
      }
    }
    return nullptr;
  }

  // Nightfall #126: one monitor left of HDMI-1, one right, one above.
  std::vector<monitor_t> arranged() {
    return {
      {"Meta-0", 0, 1080, 1920, 1080, 1},
      {"HDMI-1", 1920, 1080, 1920, 1080, 0},
      {"Meta-1", 3840, 1080, 1920, 1080, 2},
      {"Meta-2", 1920, 0, 1920, 1080, 3},
    };
  }
}  // namespace

TEST(MutterLayout, ValidNeedsTouchingMonitorsFromTheOrigin) {
  EXPECT_TRUE(layout::valid(arranged()));
  EXPECT_FALSE(layout::valid({{"A", 0, 0, 1920, 1080}, {"B", 2000, 0, 1920, 1080}}));  // A gap.
  EXPECT_FALSE(layout::valid({{"A", 0, 0, 1920, 1080}, {"B", 1000, 0, 1920, 1080}}));  // Overlap.
  EXPECT_FALSE(layout::valid({{"A", 10, 0, 1920, 1080}, {"B", 1930, 0, 1920, 1080}}));  // Offset.
  EXPECT_FALSE(layout::valid({{"A", 0, 0, 1920, 1080}, {"B", 1920, 1080, 1920, 1080}}));  // Corners only.
}

TEST(MutterLayout, RemovingTheLastSlotKeepsTheRest) {
  layout::memory_t memory;
  layout::remember(memory, arranged());
  // Mutter's row after Meta-2 (slot 3) went: the issue's offsets, less the removed monitor.
  const std::vector<monitor_t> row {
    {"HDMI-1", 0, 0, 1920, 1080, 0},
    {"Meta-0", 1920, 0, 1920, 1080, 1},
    {"Meta-1", 3840, 0, 1920, 1080, 2},
  };
  const auto kept = layout::restore(memory, row, {});
  ASSERT_TRUE(kept);
  EXPECT_EQ(find(*kept, "Meta-0")->x, 0);
  EXPECT_EQ(find(*kept, "HDMI-1")->x, 1920);
  EXPECT_EQ(find(*kept, "Meta-1")->x, 3840);
  EXPECT_EQ(find(*kept, "HDMI-1")->y, 0);
}

TEST(MutterLayout, AReaddedSlotReturnsToItsPlace) {
  layout::memory_t memory;
  layout::remember(memory, arranged());
  // Slot 3 removed: the host kept the rest where they were (moved up, as nothing is above now).
  layout::remember(memory, {{"Meta-0", 0, 0, 1920, 1080, 1}, {"HDMI-1", 1920, 0, 1920, 1080, 0}, {"Meta-1", 3840, 0, 1920, 1080, 2}});
  // Added again: Mutter's row has it at the end, under another connector name.
  const std::vector<monitor_t> row {
    {"HDMI-1", 0, 0, 1920, 1080, 0},
    {"Meta-0", 1920, 0, 1920, 1080, 1},
    {"Meta-1", 3840, 0, 1920, 1080, 2},
    {"Meta-3", 5760, 0, 1920, 1080, 3},
  };
  const auto kept = layout::restore(memory, row, {{3, {5760, 0}}});
  ASSERT_TRUE(kept);
  EXPECT_EQ(find(*kept, "Meta-3")->x, 1920);
  EXPECT_EQ(find(*kept, "Meta-3")->y, 0);
  EXPECT_EQ(find(*kept, "HDMI-1")->y, 1080);
}

TEST(MutterLayout, NewSlotsGoWhereThePlanPutsThem) {
  layout::memory_t memory;
  layout::remember(memory, {{"HDMI-1", 0, 0, 1920, 1080, 0}, {"Meta-0", 0, 1080, 1920, 1080, 1}});
  const std::vector<monitor_t> now {
    {"HDMI-1", 0, 0, 1920, 1080, 0},
    {"Meta-0", 1920, 0, 1920, 1080, 1},
    {"Meta-1", 3840, 0, 1920, 1080, 2},
  };
  const auto kept = layout::restore(memory, now, {{2, {1920, 0}}});
  ASSERT_TRUE(kept);
  EXPECT_EQ(find(*kept, "Meta-0")->y, 1080);  // Remembered: under HDMI-1.
  EXPECT_EQ(find(*kept, "Meta-1")->x, 1920);  // Planned: right of HDMI-1.
}

TEST(MutterLayout, ARearrangedDeskIsLeftAlone) {
  layout::memory_t memory;
  layout::remember(memory, {{"A", 0, 0, 1920, 1080, 0}, {"B", 1920, 0, 1920, 1080, 0}, {"Meta-0", 3840, 0, 1920, 1080, 1}});
  // The user swapped the physical monitors since.
  const std::vector<monitor_t> now {{"B", 0, 0, 1920, 1080, 0}, {"A", 1920, 0, 1920, 1080, 0}, {"Meta-0", 3840, 0, 1920, 1080, 1}};
  EXPECT_FALSE(layout::restore(memory, now, {}));
}

TEST(MutterLayout, NothingToKeepWithoutMemoryOrAGap) {
  layout::memory_t memory;
  EXPECT_FALSE(layout::restore(memory, arranged(), {}));
  // A physical-only desk says nothing about virtual monitors.
  layout::remember(memory, {{"HDMI-1", 0, 0, 1920, 1080, 0}});
  EXPECT_TRUE(memory.physical.empty());
  // Removing the monitor that joined the others leaves a gap: fall back to the plan.
  layout::remember(memory, {{"Meta-0", 0, 0, 1920, 1080, 1}, {"Meta-1", 1920, 0, 1920, 1080, 2}, {"HDMI-1", 3840, 0, 1920, 1080, 0}});
  EXPECT_FALSE(layout::restore(memory, {{"HDMI-1", 0, 0, 1920, 1080, 0}, {"Meta-0", 1920, 0, 1920, 1080, 1}}, {}));
}
