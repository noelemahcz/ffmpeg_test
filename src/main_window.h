#pragma once


#include <QWidget>


class MainPreview;


class MainWindow final : public QWidget {
  Q_OBJECT

public:
  explicit MainWindow(QWidget* parent = nullptr);
  ~MainWindow() override;

public:
  [[nodiscard]] auto preview() const -> MainPreview* { return preview_; }

signals:
  void requestClose();

protected:
  void closeEvent(QCloseEvent* event) override;

private:
  MainPreview* preview_;
};
