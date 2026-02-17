#pragma once


#include "frame_convertor.h"

#include <QWidget>


class QPaintEvent;


class MainPreview final : public QWidget {
  Q_OBJECT

public:
  explicit MainPreview(QWidget* parent = nullptr);
  ~MainPreview() override;

public:
  [[nodiscard]] auto currentImage() const -> frame_convertor::image const& { return current_image_; }

public slots:
  void receiveImage(frame_convertor::image image);

protected:
  void paintEvent(QPaintEvent* event) override;

private:
  frame_convertor::image current_image_;
};
