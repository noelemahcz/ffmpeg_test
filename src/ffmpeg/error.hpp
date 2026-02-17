#pragma once


extern "C" {
#include <libavutil/error.h>
}

#include <array>
#include <string_view>


namespace ffmpeg {


class [[nodiscard]] error_code {
public:
  // FIXME: Should success states be allowed?
  static constexpr int success = 0;

private:
  int ec_{success};
  // FIXME: Maybe too large for a lightweight type!
  mutable std::array<char, AV_ERROR_MAX_STRING_SIZE> msg_{};

public:
  // FIXME: Should defaulted to a success state?
  constexpr error_code() noexcept = default;

  constexpr /*implicit*/ error_code(int ec) noexcept : ec_{ec} {}

  [[nodiscard]] constexpr auto is(int ec) const noexcept -> bool { return ec_ == ec; }

  [[nodiscard]] constexpr explicit operator bool() const noexcept { return ec_ < 0; }

  // ---------------------------------------------------------------------------
  // L-value Ref-qualified Overloads (&)
  // For long-lived objects: requires lazy initialization check.
  // ---------------------------------------------------------------------------

  [[nodiscard]] auto message() const& noexcept -> char const* {
    ensure_init();
    return msg_.data();
  }

  // [[nodiscard]] operator std::string_view() const& noexcept {
  //   ensure_init();
  //   return std::string_view{msg_.data()};
  // }

  // ---------------------------------------------------------------------------
  // R-value Ref-qualified Overloads (&&)
  // Optimization for temporary objects (e.g., AVError(ret).message()).
  // We assume a fresh temporary is definitely uninitialized, saving one branch instruction.
  // ---------------------------------------------------------------------------

  [[nodiscard]] auto message() const&& noexcept -> char const* {
    force_init();
    return msg_.data();
  }

  // [[nodiscard]] operator std::string_view() const&& noexcept {
  //   force_init();
  //   return std::string_view{msg_.data()};
  // }

private:
  void ensure_init() const noexcept {
    // Check sentinel: msg_ is zero-initialized.
    // If msg_[0] is 0, av_strerror has not run yet.
    //
    // SAFETY GUARANTEE:
    // According to FFmpeg av_strerror source code (v8.0+), the function guarantees
    // writing a non-empty string (e.g., fallback to "Error number %d occurred").
    // Thus, it is impossible for an initialized buffer to start with '\0'.
    //
    // We mark this as LIKELY because this object is typically transient (used once for logging).
    // Therefore, the "first access" is the dominant path, effectively making initialization the hot path.
    if (msg_[0] == '\0') [[likely]] {
      force_init();
    }
  }

  void force_init() const noexcept { av_strerror(ec_, msg_.data(), msg_.size()); }
};


} // namespace ffmpeg
