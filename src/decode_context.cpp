#include "decode_context.h"

#include "utils/scope_guard.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include <cassert>

#include <system_error>


static constexpr size_t default_frame_queue_size = 8;


decode_context::decode_context() : frame_queue_(default_frame_queue_size) {
}


auto decode_context::open_video(gsl::czstring filename) noexcept -> std::expected<void, ffmpeg::error_code> {
  if (codec_ctx_ != nullptr) {
    return std::unexpected{AVERROR(EINVAL)};
  }

  if (ffmpeg::error_code ec = avformat_open_input(&format_ctx_, filename, nullptr, nullptr)) {
    return std::unexpected{ec};
  }

  auto _free_format_ctx = utils::scope_exit([this] noexcept { avformat_close_input(&format_ctx_); });

  if (ffmpeg::error_code ec = avformat_find_stream_info(format_ctx_, nullptr)) {
    return std::unexpected{ec};
  }

  AVCodec const* codec = nullptr;

  int video_stream_idx = av_find_best_stream(format_ctx_, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
  if (video_stream_idx < 0) {
    return std::unexpected{video_stream_idx};
  }

  video_stream_idx_ = video_stream_idx;
  auto _reset_video_stream_idx = utils::scope_exit([this] noexcept { video_stream_idx_ = AVERROR_STREAM_NOT_FOUND; });

  codec_ctx_ = avcodec_alloc_context3(codec);
  assert(codec_ctx_ != nullptr);

  auto _free_codec_ctx = utils::scope_exit([this] noexcept { avcodec_free_context(&codec_ctx_); });

  AVStream const* video_stream = format_ctx_->streams[video_stream_idx];
  if (ffmpeg::error_code ec = avcodec_parameters_to_context(codec_ctx_, video_stream->codecpar)) {
    return std::unexpected{ec};
  }

  if (ffmpeg::error_code ec = avcodec_open2(codec_ctx_, codec, nullptr)) {
    return std::unexpected{ec};
  }

  _reset_video_stream_idx.dismiss();
  _free_codec_ctx.dismiss();
  _free_format_ctx.dismiss();

  return {};
}


auto decode_context::start() noexcept -> std::expected<void, ffmpeg::error_code> {
  if (codec_ctx_ == nullptr) {
    return std::unexpected{AVERROR(EINVAL)};
  }

  try {
    decode_thread_ = std::jthread{&decode_context::decode_loop, this};
  } catch (std::system_error const&) {
    // https://en.cppreference.com/w/cpp/thread/thread/thread.html
    // `std::system_error` if the thread could not be started. The exception may represent the error condition
    // `std::errc::resource_unavailable_try_again` or another implementation-specific error condition.
    return std::unexpected{AVERROR(EAGAIN)};
  }

  return {};
}


void decode_context::stop() noexcept {
  frame_queue_.interrupt();
}


// auto decode_context::try_peek_frame() noexcept -> std::expected<ffmpeg::frame*, ffmpeg::error_code> {
//   auto slot_exp = frame_queue_.try_peek();
//   if (!slot_exp) {
//     switch (slot_exp.error()) {
//     case frame_queue::error::interrupted:
//       return std::unexpected{AVERROR(ECANCELED)}; // Interrupted!
//     case frame_queue::error::unavailable:
//       return std::unexpected{AVERROR(EAGAIN)};
//     default:
//       std::unreachable();
//     }
//   }
//
//   auto& slot = *slot_exp;
//   if (slot->ec) {
//     return std::unexpected{slot->ec};
//   }
//
//   return &slot->frame;
// }


auto decode_context::fetch_frame() noexcept -> std::expected<ffmpeg::frame, ffmpeg::error_code> {
  auto slot_exp = frame_queue_.consume();
  if (!slot_exp) {
    return std::unexpected{AVERROR(ECANCELED)}; // Interrupted!
  }

  auto& slot = *slot_exp;
  if (slot->ec) {
    return std::unexpected{slot->ec};
  }

  ffmpeg::frame frame;
  frame.take_ref_from(slot->frame);

  return frame; // Implicit move here.
}


auto decode_context::video_time_base() const noexcept -> AVRational {
  assert(codec_ctx_ != nullptr);
  return format_ctx_->streams[video_stream_idx_]->time_base;
}


void decode_context::decode_loop() noexcept {
  auto const push_error = [this](ffmpeg::error_code const& ec) noexcept -> bool {
    if (auto slot_exp = frame_queue_.acquire_produce_slot()) {
      (*slot_exp)->ec = ec;
      return true;
    }
    return false; // Interrupted!
  };

  AVPacket* packet = av_packet_alloc();
  assert(packet != nullptr);

  ffmpeg::frame frame;

  for (;;) {
    if (ffmpeg::error_code ec = av_read_frame(format_ctx_, packet)) {
      push_error(ec);
      break;
    }

    if (packet->stream_index != video_stream_idx_) {
      continue;
    }

    if (ffmpeg::error_code ec = avcodec_send_packet(codec_ctx_, packet)) {
      push_error(ec);
      break;
    }

    av_packet_unref(packet);

    ffmpeg::error_code ec = avcodec_receive_frame(codec_ctx_, frame.get());

    if (!ec) {
      auto slot_exp = frame_queue_.acquire_produce_slot();
      if (!slot_exp) {
        break; // Interrupted!
      }

      auto& slot = *slot_exp;
      slot->ec = ffmpeg::error_code::success; // FIXME: Is this necessary?
      slot->frame.take_ref_from(frame);
      continue;
    }

    if (ec.is(AVERROR(EAGAIN))) {
      continue;
    }

    if (ec.is(AVERROR_EOF)) {
      push_error(ec);
      break;
    }
  }

  av_packet_free(&packet);
}
