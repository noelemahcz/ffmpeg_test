#include "frame_convertor.h"

#include "ffmpeg/frame.hpp"

extern "C" {
#include "libswscale/swscale.h"
}

#include <system_error>


static constexpr size_t default_image_queue_size = 8;


frame_convertor::frame_convertor() : image_queue_(default_image_queue_size) {
}


auto frame_convertor::open_video(gsl::czstring filename) noexcept -> std::expected<void, ffmpeg::error_code> {
  return ff_context_.open_video(filename);
}


auto frame_convertor::start() noexcept -> std::expected<void, ffmpeg::error_code> {
  // FIXME: Check is opened.

  if (auto exp = ff_context_.start(); !exp) {
    return exp;
  }

  try {
    convert_thread_ = std::jthread{&frame_convertor::convert_loop, this};
  } catch (std::system_error const&) {
    // https://en.cppreference.com/w/cpp/thread/thread/thread.html
    // `std::system_error` if the thread could not be started. The exception may represent the error condition
    // `std::errc::resource_unavailable_try_again` or another implementation-specific error condition.
    return std::unexpected{AVERROR(EAGAIN)};
  }

  return {};
}


void frame_convertor::stop() noexcept {
  image_queue_.interrupt();
  ff_context_.stop();
}


auto frame_convertor::fetch_image() noexcept -> std::expected<image, ffmpeg::error_code> {
  auto slot_exp = image_queue_.consume();
  if (!slot_exp) {
    return std::unexpected{AVERROR(ECANCELED)}; // Interrupted!
  }

  auto& slot = *slot_exp;
  if (slot->ec) {
    return std::unexpected{slot->ec};
  }

  // FIXME: Don't move `QImage`, reuse buffer instead.
  return std::move(slot->image); // Explicit move required here.
}


auto frame_convertor::try_peek_image() noexcept -> std::expected<image*, ffmpeg::error_code> {
  auto slot_exp = image_queue_.try_peek();
  if (!slot_exp) {
    switch (slot_exp.error()) {
    case image_queue::error::interrupted:
      return std::unexpected{AVERROR(ECANCELED)}; // Interrupted!
    case image_queue::error::unavailable:
      return std::unexpected{AVERROR(EAGAIN)};
    default:
      std::unreachable();
    }
  }

  auto& slot = *slot_exp;
  if (slot->ec) {
    return std::unexpected{slot->ec};
  }

  return &slot->image;
}


void frame_convertor::discard_image() noexcept {
  image_queue_.next();
}


void frame_convertor::convert_loop() noexcept {
  auto const time_base_factor = av_q2d(ff_context_.video_time_base());

  auto const push_error = [this](ffmpeg::error_code const& ec) noexcept -> bool {
    if (auto slot_exp = image_queue_.acquire_produce_slot()) {
      (*slot_exp)->ec = ec;
      return true;
    }
    return false; // Interrupted!
  };

  for (;;) {
    auto frame_exp = ff_context_.fetch_frame();
    if (!frame_exp) {
      push_error(frame_exp.error());
      break;
    }

    ffmpeg::frame& frame = *frame_exp;
    auto width = frame->width;
    auto height = frame->height;

    sws_ctx_ = sws_getCachedContext(sws_ctx_, width, height, static_cast<AVPixelFormat>(frame->format), width, height,
                                    AV_PIX_FMT_RGB24, SWS_BILINEAR, nullptr, nullptr, nullptr);

    // FIXME: Should be `AVERROR(ENOMEM)`?
    assert(sws_ctx_ != nullptr);

    QImage image{width, height, QImage::Format::Format_RGB888};

    uint8_t* data[4]{};
    data[0] = image.bits();

    int linesize[4]{};
    linesize[0] = image.bytesPerLine();

    // FIXME: Use `sws_scale_frame` instead.
    int output_height = sws_scale(sws_ctx_, frame->data, frame->linesize, 0, height, data, linesize);
    if (output_height < 0) {
      push_error(output_height);
      break;
    }

    auto slot_exp = image_queue_.acquire_produce_slot();
    if (!slot_exp) {
      break; // Interrupted!
    }

    auto& slot = *slot_exp;
    // FIXME: Don't move `QImage`, reuse buffer instead.
    slot->image.img = std::move(image);
    slot->image.pts = static_cast<double>(frame->pts) * time_base_factor;
  }

  sws_free_context(&sws_ctx_);
}
