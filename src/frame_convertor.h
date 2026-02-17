#pragma once

#include "utils/spsc_queue.hpp"

#include "ffmpeg/chrono.hpp"
#include "ffmpeg/error.hpp"

#include "decode_context.h"

#include <QImage>

#include <gsl/zstring>

#include <expected>
#include <thread>


struct SwsContext;


class frame_convertor final {
public:
  struct image {
    QImage img;
    double pts;
  };

public:
  frame_convertor();

public:
  [[nodiscard]] auto open_video(gsl::czstring filename) noexcept -> std::expected<void, ffmpeg::error_code>;

  [[nodiscard]] auto start() noexcept -> std::expected<void, ffmpeg::error_code>;
  void stop() noexcept;

  [[nodiscard]] auto fetch_image() noexcept -> std::expected<image, ffmpeg::error_code>;

  [[nodiscard]] auto try_peek_image() noexcept -> std::expected<image*, ffmpeg::error_code>;
  void discard_image() noexcept;

private:
  void convert_loop() noexcept;

private:
  struct convert_result {
    ffmpeg::error_code ec;
    image image;
  };
  using image_queue = spsc_queue<convert_result>;

private:
  decode_context ff_context_;
  SwsContext* sws_ctx_ = nullptr;

  image_queue image_queue_;

  // FIXME: `std::jthread` overhead & manual join.
  // `std::jthread` should be defined at the very bottom.
  std::jthread convert_thread_;
};
