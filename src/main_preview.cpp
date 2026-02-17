#include "main_preview.h"

#include <QPainter>


MainPreview::MainPreview(QWidget* parent)
    : QWidget(parent),
      // Fake image with `pts == 0`
      current_image_({}, 0) {
}


MainPreview::~MainPreview() {
}


void MainPreview::receiveImage(frame_convertor::image image) {
  current_image_ = std::move(image);
  update();
}


void MainPreview::paintEvent(QPaintEvent* /*event*/) {
  QPainter painter{this};
  painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

  QSize widgetSize = size();
  QSize imageSize = current_image_.img.size();
  QSize scaledSize = imageSize.scaled(widgetSize, Qt::KeepAspectRatio);

  int x = (widgetSize.width() - scaledSize.width()) / 2;
  int y = (widgetSize.height() - scaledSize.height()) / 2;

  painter.drawImage(QRect{x, y, scaledSize.width(), scaledSize.height()}, current_image_.img);
}


// void MainPreview::paintEvent(QPaintEvent* /*event*/) {
//   QPainter painter{this};
//
//   // FIXME: `Qt::SmoothTransformation` is very slow, take about 10+ ms.
//   QImage scaled_img = current_image_.img.scaled(size(), Qt::KeepAspectRatio, Qt::FastTransformation);
//   int x = (this->width() - scaled_img.width()) / 2;
//   int y = (this->height() - scaled_img.height()) / 2;
//
//   painter.drawImage(x, y, scaled_img);
//
//   // QWidget::paintEvent(event);
// }
