#include "main_window.h"

#include "main_preview.h"

#include <QHBoxLayout>


MainWindow::MainWindow(QWidget* parent) : QWidget(parent) {
  preview_ = new MainPreview;

  auto main_layout = new QVBoxLayout{this};
  main_layout->setContentsMargins(0, 0, 0, 0);
  main_layout->addWidget(preview_);
}


MainWindow::~MainWindow() {
}


void MainWindow::closeEvent(QCloseEvent* event) {
  emit requestClose();
  // QWidget::closeEvent(event);
}
