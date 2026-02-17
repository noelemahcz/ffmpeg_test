#pragma once


extern "C" {
#include <libavutil/time.h>
}

#include <cassert>
#include <cstdint>

#include <chrono>
#include <mutex>
#include <ratio>


namespace ffmpeg::chrono {


class clock final {
public:
  using std_clock = std::chrono::steady_clock;

  using std_duration = std_clock::duration;
  using std_time_point = std_clock::time_point;

  static_assert(std::chrono::microseconds::min() <= std::chrono::duration<int64_t, std::micro>::min());
  static_assert(std::chrono::microseconds::max() >= std::chrono::duration<int64_t, std::micro>::max());
  using ff_duration = std::chrono::microseconds;
  using ff_time_point = std::chrono::time_point<clock, ff_duration>;

public:
  [[nodiscard]] static auto ff_to_std(ff_time_point ff_tp) /*noexcept*/ -> std_time_point {
    ensure_synced_with_std();
    return std_time_base_ + (ff_tp - ff_time_base_);
  }

  [[nodiscard]] static auto std_to_ff(std_time_point std_tp) /*noexcept*/ -> ff_time_point {
    ensure_synced_with_std();
    // `std::chrono::round` uses "Gaussian/Banker's rounding" (i.e., rounding half to even).
    return ff_time_base_ + std::chrono::round<ff_duration>(std_tp - std_time_base_);
  }

  // Returns the current time of FFmpeg's internal clock.
  // It is a simple wrapper around `av_gettime_relative`.
  [[nodiscard]] static auto unsynced_now() noexcept -> ff_time_point {
    return ff_time_point{ff_duration{av_gettime_relative()}};
  }

  // Returns the current time synchronized with `std::steady_clock`.
  [[nodiscard]] static auto synced_now() /*noexcept*/ -> std_time_point { return ff_to_std(unsynced_now()); }

private:
  static void ensure_synced_with_std() /*noexcept*/ {
    std::call_once(init_flag_, sync_with_std); // May throw `std::system_error` here.
  }

  static void sync_with_std() noexcept {
    static constexpr auto samples = 20;

    assert(av_gettime_relative_is_monotonic());

    std_time_point best_std_tp;
    ff_time_point best_ff_tp;

    auto min_duration = std_duration::max();
    for (auto i = 0; i < samples; ++i) {

      auto const time_begin = std_clock::now();
      auto const ff_tp = unsynced_now();
      auto const time_end = std_clock::now();

      auto const duration = time_end - time_begin;
      if (duration < min_duration) {
        min_duration = duration;
        best_std_tp = time_begin + (duration / 2);
        best_ff_tp = ff_tp;
      }
    }

    std_time_base_ = best_std_tp;
    ff_time_base_ = best_ff_tp;

    // FIXME: Debug log?
  }

private:
  inline static std::once_flag init_flag_;
  inline static std_time_point std_time_base_;
  inline static ff_time_point ff_time_base_;
};


namespace detail {
template <typename T, template <typename...> typename Tp>
inline constexpr bool is_specialization_v = false;

template <template <typename...> typename Tp, typename... Ts>
inline constexpr bool is_specialization_v<Tp<Ts...>, Tp> = true;

template <typename T, template <typename...> typename Tp>
concept specialization_of = is_specialization_v<T, Tp>;
} // namespace detail


template <detail::specialization_of<std::chrono::duration>... Durations>
  requires(sizeof...(Durations) > 1)
[[nodiscard]] constexpr auto min_duration(Durations... durations) noexcept -> std::common_type_t<Durations...> {
  if constexpr (sizeof...(Durations) == 2) {
    return std::min(std::common_type_t<Durations...>(durations)...);
  } else {
    return std::min({std::common_type_t<Durations...>(durations)...});
  }
}


template <detail::specialization_of<std::chrono::duration>... Durations>
  requires(sizeof...(Durations) > 1)
[[nodiscard]] constexpr auto max_duration(Durations... durations) noexcept -> std::common_type_t<Durations...> {
  if constexpr (sizeof...(Durations) == 2) {
    return std::max(std::common_type_t<Durations...>(durations)...);
  } else {
    return std::max({std::common_type_t<Durations...>(durations)...});
  }
}


} // namespace ffmpeg::chrono
