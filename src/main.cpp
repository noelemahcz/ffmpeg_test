#include "frame_convertor.h"
#include "main_preview.h"
#include "main_window.h"

#include "ffmpeg/chrono.hpp"

#include <QApplication>

#include <cmath> // For `isnan`

#include <algorithm> // For `std::min`
#include <chrono>
#include <concepts>
#include <print>
#include <thread>

// For `timeBeginPeriod` & `timeEndPeriod`.
#include <Windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")

// FIXME: Test
#include "utils/variant.hpp"
#include <memory>
std::shared_ptr<int> p;


#if defined(_MSC_VER) && !defined(__clang__)
#define NO_UNIQUE_ADDRESS [[msvc::no_unique_address]]
#else
#define NO_UNIQUE_ADDRESS [[no_unique_address]]
#endif


template <std::invocable<std::chrono::steady_clock::duration> F>
class [[nodiscard]] bench_scope final {
public:
  using clock = std::chrono::steady_clock;
  using time_point = clock::time_point;
  using duration = clock::duration;

public:
  template <typename Callback>
    requires std::constructible_from<F, Callback>
  explicit bench_scope(Callback&& callback) : callback_(std::forward<Callback>(callback)), time_begin_(clock::now()) {}

  ~bench_scope() { callback_(clock::now() - time_begin_); }

public:
  bench_scope(bench_scope const&) = delete;
  bench_scope& operator=(bench_scope const&) = delete;
  bench_scope(bench_scope&&) = delete;
  bench_scope& operator=(bench_scope&&) = delete;

private:
  NO_UNIQUE_ADDRESS F callback_;
  time_point time_begin_;
};


template <std::invocable<std::chrono::steady_clock::duration> Callback>
bench_scope(Callback) -> bench_scope<Callback>;


[[nodiscard]] static auto time_sec() noexcept -> double {
  return static_cast<double>(av_gettime_relative()) / 1000000.0;
}


static void sleep_sec(double sec) noexcept {
  av_usleep(static_cast<int64_t>(sec * 1000000.0));
}


static auto event_loop(MainWindow& main_window, frame_convertor& renderer) -> int {
  using namespace std::chrono_literals;
  using std::chrono::microseconds;
  using ffmpeg::chrono::clock;
  using ffmpeg::chrono::min_duration;
  using fseconds = std::chrono::duration<double>;

  constexpr auto kDefaultRefreshRate = fseconds{5ms};
  constexpr auto k60FPS = fseconds{1.0 / 60};

  timeBeginPeriod(1);

  MainPreview* preview = main_window.preview();

  bool run = true;
  QObject::connect(&main_window, &MainWindow::requestClose, [&] {
    renderer.stop();
    run = false;
  });

  clock::ff_time_point frame_timer;
  fseconds remaining_time;

  while (run) {
    std::chrono::nanoseconds process_events_duration;
    {
      bench_scope bench{[&process_events_duration](decltype(process_events_duration) duration) {
        process_events_duration = duration;
      }};
      QApplication::processEvents(QEventLoop::AllEvents);
    }

    if (remaining_time > fseconds::zero()) {
      std::this_thread::sleep_for(remaining_time);
    }
    remaining_time = kDefaultRefreshRate;

    auto image_exp = renderer.try_peek_image();
    if (!image_exp) {
      if (image_exp.error().is(AVERROR(ECANCELED))) {
        break; // Interrupted!
      }
      if (image_exp.error().is(AVERROR(EAGAIN))) {
        continue;
      }
      std::unreachable();
    }

    auto& image = *image_exp;
    auto const& current_image = preview->currentImage();

    auto duration = fseconds{image->pts - current_image.pts};
    if (/*isnan(duration) ||*/ duration <= fseconds::zero() /*|| duration > is->max_frame_duration*/) {
      // FIXME: is->max_frame_duration = (ic->iformat->flags & AVFMT_TS_DISCONT) ? 10.0 : 3600.0;
      // FIXME: duration = frame.duration;
      duration = k60FPS;
    }

    if (frame_timer == clock::ff_time_point{}) {
      frame_timer = clock::unsynced_now();
    }

    auto time_now = clock::unsynced_now();

    auto expected_frame_time = frame_timer + duration;
    if (time_now < expected_frame_time) {
      remaining_time = min_duration(remaining_time, expected_frame_time - time_now);
      continue;
    }

    frame_timer += std::chrono::round<clock::ff_duration>(duration);
    // if (delay > 0 && time - frame_timer > AV_SYNC_THRESHOLD_MAX) {
    //   frame_timer = time;
    // }

    std::chrono::nanoseconds receive_image_duration;
    {
      bench_scope bench{
          [&receive_image_duration](decltype(receive_image_duration) duration) { receive_image_duration = duration; }};
      // FIXME: Don't move `QImage`, reuse buffer instead.
      preview->receiveImage(std::move(*image));
      renderer.discard_image();
    }

    std::println("time {} | frame_timer {} | duration {} | processEvents {} | receiveImage {}",
                 std::chrono::round<microseconds>(time_now.time_since_epoch()),
                 std::chrono::round<microseconds>(frame_timer.time_since_epoch()),
                 std::chrono::round<microseconds>(duration), std::chrono::round<microseconds>(process_events_duration),
                 std::chrono::round<microseconds>(receive_image_duration));
  }

  timeEndPeriod(1);

  QApplication::processEvents(QEventLoop::AllEvents);
  return 0;
}

auto main(int argc, char* argv[]) -> int {
  auto app = QApplication{argc, argv};

  MainWindow main_window;
  main_window.resize(960, 600);
  main_window.show();

  frame_convertor renderer;
  if (auto exp = renderer.open_video(R"(C:\Users\ZCham\Videos\2025-12-05 18-52-00.mp4)"); !exp) {
    std::print(stderr, "[renderer.open_video] {}", exp.error().message());
    return 1;
  }

  if (auto exp = renderer.start(); !exp) {
    std::print(stderr, "[renderer.start] {}", exp.error().message());
    return 1;
  }

  // return QApplication::exec();
  return event_loop(main_window, renderer);

  // void* iter = nullptr;
  // while (auto const* const codec = av_codec_iterate(&iter)) {
  //   if (av_codec_is_decoder(codec) != 0 && codec->type == AVMEDIA_TYPE_VIDEO) {
  //     std::println("Decoder: [{}] {} ({})", std::to_underlying(codec->id), codec->name, codec->long_name);
  //   }
  // }
  //
}


// #include <QApplication>
// #include <QHBoxLayout>
// #include <QListWidget>
// #include <QWidget>


// auto main(int argc, char* argv[]) -> int {
//   auto const app = QApplication{argc, argv};
//
//   auto* list = new QListWidget;
//
//   void* iter = nullptr;
//   while (auto const* const muxers = av_muxer_iterate(&iter)) {
//     list->addItem(muxers->long_name);
//     qDebug() << std::format("[{}] {}", muxers->name, muxers->long_name);
//   }
//
//   auto* widget = new QWidget;
//   widget->setObjectName("mainWindow");
//   widget->resize(800, 600);
//   widget->setStyleSheet("#mainWindow { background-color: #FFFFFF; }");
//   widget->show();
//
//   auto* const layout = new QHBoxLayout{widget};
//   layout->setContentsMargins(20, 20, 20, 20);
//   layout->addWidget(list);
//
//   return QApplication::exec();
// }
