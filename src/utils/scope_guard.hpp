#pragma once


#include "config.h"

#include <concepts>
#include <type_traits>
#include <utility>


namespace utils {


template <std::invocable<> F>
class [[nodiscard]] scope_guard final {
public:
  template <typename Callback>
    requires std::constructible_from<F, Callback>
  constexpr explicit scope_guard(Callback&& callback) noexcept(std::is_nothrow_constructible_v<F, Callback>)
      : callback_(std::forward<Callback>(callback)) {}

  constexpr ~scope_guard() noexcept {
    if (!dismissed_) {
      std::forward<F>(callback_)();
    }
  }

public:
  scope_guard(scope_guard const&) = delete;
  scope_guard& operator=(scope_guard const&) = delete;
  scope_guard(scope_guard&&) = delete;
  scope_guard& operator=(scope_guard&&) = delete;

public:
  constexpr void dismiss() noexcept { dismissed_ = true; }

private:
  NO_UNIQUE_ADDRESS F callback_;
  bool dismissed_ = false;
};


template <std::invocable<> Callback>
scope_guard(Callback) -> scope_guard<Callback>;


template <std::invocable<> Callback>
[[nodiscard]] constexpr auto
scope_exit(Callback&& callback) noexcept(noexcept(scope_guard<Callback>{std::forward<Callback>(callback)}))
    -> scope_guard<Callback> {
  return scope_guard<Callback>{std::forward<Callback>(callback)};
}


} // namespace utils


#undef NO_UNIQUE_ADDRESS
