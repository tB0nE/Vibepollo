#pragma once
#include <charconv>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>
namespace virtual_display_modes {
using modes_t = std::vector<std::pair<int, int>>;
/// Each entry is `WxH` or `WxH@HZ`. A refresh the client asks for must fall in this range.
inline constexpr int min_refresh_hz = 24;
inline constexpr int max_refresh_hz = 1000;

namespace detail {
// One entry's size and refresh (0 when it names none). False when malformed.
inline bool entry(std::string_view item, int &w, int &h, int &hz) {
  hz = 0;
  if (const auto at = item.find('@'); at != std::string_view::npos) {
    const auto rate = item.substr(at + 1);
    auto r = std::from_chars(rate.data(), rate.data() + rate.size(), hz);
    if (rate.empty() || r.ec != std::errc{} || r.ptr != rate.data() + rate.size()) return false;
    if (hz < min_refresh_hz || hz > max_refresh_hz) return false;
    item = item.substr(0, at);
  }
  const auto x = item.find('x');
  if (x == std::string_view::npos) return false;
  w = 0; h = 0;
  auto a = std::from_chars(item.data(), item.data()+x, w);
  auto b = std::from_chars(item.data()+x+1, item.data()+item.size(), h);
  if (a.ec != std::errc{} || b.ec != std::errc{} || a.ptr != item.data()+x || b.ptr != item.data()+item.size()) return false;
  if ((w != 0 || h != 0) && (w < 320 || h < 240 || w > 8192 || h > 8192 || w%2 || h%2 || 1LL*w*h > 35389440)) return false;
  return true;
}

// Calls f(w, h, hz) for each entry. Empty text names nothing and is valid.
template <class F>
inline bool each(std::string_view text, int count, F &&f) {
  if (text.empty()) return true;
  int n = 0;
  while (!text.empty()) {
    const auto comma = text.find(',');
    int w, h, hz;
    if (!entry(text.substr(0, comma), w, h, hz)) return false;
    f(w, h, hz);
    if (++n > 64) return false;
    if (comma == std::string_view::npos) break;
    text.remove_prefix(comma+1);
    if (text.empty()) return false;
  }
  return n == count;
}
}  // namespace detail

// Empty dimensions inherit the physical primary. Request scoped, never global.
inline std::optional<modes_t> parse(std::string_view text, int count) {
  modes_t modes;
  if (!detail::each(text, count, [&](int w, int h, int) { modes.emplace_back(w, h); })) return std::nullopt;
  return modes;
}
/// The refresh each display asks for, in hertz; 0 keeps the host's own choice. Empty when
/// no display asks for one, or the text is malformed.
inline std::vector<int> refreshes(std::string_view text, int count) {
  std::vector<int> rates;
  bool any = false;
  if (!detail::each(text, count, [&](int, int, int hz) { rates.push_back(hz); any = any || hz > 0; })) return {};
  if (!any) rates.clear();
  return rates;
}
inline bool has_refresh(std::string_view text) {
  return text.find('@') != std::string_view::npos;
}
inline int refresh(const std::vector<int> &rates, int index) {
  return index >= 0 && index < static_cast<int>(rates.size()) ? rates[index] : 0;
}
inline std::pair<int,int> size(const modes_t &modes, int index, int w, int h) {
  if (index >= 0 && index < static_cast<int>(modes.size()) && modes[index].first > 0) return modes[index];
  return {w,h};
}
}
