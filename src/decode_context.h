#pragma once


#include "utils/spsc_queue.hpp"

#include "ffmpeg/error.hpp"
#include "ffmpeg/frame.hpp"

#include <gsl/zstring>

#include <expected>
#include <thread>


struct AVFormatContext;
struct AVCodecContext;


class decode_context final {
public:
  decode_context();

public:
  [[nodiscard]] auto open_video(gsl::czstring filename) noexcept -> std::expected<void, ffmpeg::error_code>;

  [[nodiscard]] auto start() noexcept -> std::expected<void, ffmpeg::error_code>;
  void stop() noexcept;

  [[nodiscard]] auto fetch_frame() noexcept -> std::expected<ffmpeg::frame, ffmpeg::error_code>;
  // [[nodiscard]] auto try_peek_frame() noexcept -> std::expected<ffmpeg::frame*, ffmpeg::error_code>;

public:
  [[nodiscard]] auto video_time_base() const noexcept -> AVRational;

private:
  void decode_loop() noexcept;

private:
  struct decode_result {
    ffmpeg::error_code ec;
    ffmpeg::frame frame;
  };
  using frame_queue = spsc_queue<decode_result>;

private:
  AVFormatContext* format_ctx_ = nullptr;
  AVCodecContext* codec_ctx_ = nullptr;
  int video_stream_idx_ = AVERROR_STREAM_NOT_FOUND;

  frame_queue frame_queue_;

  // FIXME: `std::jthread` overhead & manual join.
  // `std::jthread` should be defined at the very bottom.
  std::jthread decode_thread_;
};
