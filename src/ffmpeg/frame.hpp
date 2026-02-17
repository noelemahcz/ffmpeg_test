#pragma once


extern "C" {
#include <libavutil/frame.h>
}

#include <cassert>

#include <utility>


namespace ffmpeg {


/**
 * RAII wrapper for `AVFrame` enforcing a strong invariant: internal `ptr_` is never null.
 *
 * The only exception is the "moved-from" state. Accessing a moved-from object,
 * or using it as a source for another move, is treated as Undefined Behavior (UB)
 * and guarded by assertions. A moved-from object may only be destroyed or
 * reassigned (revived).
 */
class frame final {
public:
  frame() noexcept : ptr_(av_frame_alloc()) { assert(ptr_ != nullptr); }

  ~frame() noexcept {
    if (ptr_ != nullptr) {
      av_frame_free(&ptr_);
    }
  }

  frame(frame&& other) noexcept : ptr_(std::exchange(other.ptr_, nullptr)) {}

  frame& operator=(frame&& other) noexcept {
    assert(other.ptr_ != nullptr && "Use after move (other)");
    if (this != &other) {
      if (ptr_ != nullptr) {
        av_frame_free(&ptr_);
      }
      ptr_ = std::exchange(other.ptr_, nullptr);
    }
    return *this;
  }

public:
  frame(frame const&) = delete;
  frame& operator=(frame const&) = delete;

public:
  void take_ref_from(frame& src) noexcept {
    assert(ptr_ != nullptr && "Use after move (this)");
    assert(src.ptr_ != nullptr && "Use after move (src)");
    av_frame_unref(ptr_);
    av_frame_move_ref(ptr_, src.ptr_);
  }

  void move_ref_to(frame& dst) noexcept {
    assert(ptr_ != nullptr && "Use after move (this)");
    assert(dst.ptr_ != nullptr && "Use after move (dst)");
    av_frame_unref(dst.ptr_);
    av_frame_move_ref(dst.ptr_, ptr_);
  }

  [[nodiscard]] auto get() const noexcept -> AVFrame* {
    assert(ptr_ != nullptr && "Use after move (this)");
    return ptr_;
  }

  auto operator->() const noexcept -> AVFrame* {
    assert(ptr_ != nullptr && "Use after move (this)");
    return ptr_;
  }

  auto operator*() const noexcept -> AVFrame& {
    assert(ptr_ != nullptr && "Use after move (this)");
    return *ptr_;
  }

private:
  AVFrame* ptr_;
};


} // namespace ffmpeg
