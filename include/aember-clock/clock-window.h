/**
 * @file clock-window.h
 * @brief The full-screen window: ticks every second, fetches the weather,
 *        turns taps and clicks into ClockModel actions.
 */
#pragma once

#include <QNetworkAccessManager>
#include <QPointer>
#include <QRasterWindow>
#include <QString>
#include <QTimer>
#include <functional>
#include <memory>

#include <aember-clock/alarm-sound.h>
#include <aember-clock/backlight.h>
#include <aember-clock/clock-model.h>
#include <aember-clock/wifi.h>

class QNetworkReply;

namespace aember::clock {

struct WindowOptions {
  QString settings_path = QStringLiteral("/var/lib/aember-clock/settings.json");
  bool offline = false;  ///< never ask for the weather (tests, demos)
  QString screenshot;    ///< save the first frame as PNG there
  bool quit_after_screenshot = false;
  QSize screenshot_size;  ///< empty: the window's size
  /// Open a screen at start (screenshots of every screen for the docs).
  Action start = Action::kNone;
  /// aember-auth's socket (bound in when the board has aember-auth).
  QString fleet_socket = QStringLiteral("/run/aember-auth/auth.sock");
  /// The D-Bus system bus bluetoothd is on (bound in); empty: no Bluetooth.
  QString bluetooth_bus =
      QStringLiteral("unix:path=/run/dbus/system_bus_socket");
  /// The current UTC time in seconds; tests replace it.
  std::function<qint64()> now;
};

class ClockWindow : public QRasterWindow {
 public:
  explicit ClockWindow(WindowOptions options);
  ~ClockWindow() override;
  ClockWindow(const ClockWindow&) = delete;
  ClockWindow& operator=(const ClockWindow&) = delete;

  [[nodiscard]] QImage Render(QSize size) const;
  [[nodiscard]] const ClockModel& model() const { return model_; }

  /// One second passed (the timer calls it; tests too).
  void Tick();

  /// What a reply with @p body (or @p error, if not empty) does.
  void OnWeatherReply(const QByteArray& body, const QString& error);

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void touchEvent(QTouchEvent* event) override;

 private:
  void Handle(const ClockModel::Effect& effect);
  void FetchWeather();
  void ScheduleTick();
  void TapAt(QPointF pos);
  void UpdateSound();
  void ScanWifi();
  void JoinWifi(const WifiNetwork& network);
  void CheckWifi();
  void UpdateBluetooth();

  WindowOptions options_;
  ClockModel model_;
  Backlight backlight_;
  AlarmSound sound_;
  QTimer tick_;
  QTimer weather_timer_;
  QNetworkAccessManager network_;
  QPointer<QNetworkReply> reply_;
  WpaClient wpa_;
  std::unique_ptr<BluezClient> bluez_;  ///< null: no Bluetooth
  int wifi_check_ticks_ = 0;  ///< check STATUS for this many more ticks
  QString joining_;           ///< the network a join waits for
  bool screenshot_done_ = false;
  int ticks_ = 0;
};

}  // namespace aember::clock
