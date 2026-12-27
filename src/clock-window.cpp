/**
 * @file clock-window.cpp
 * @brief Timers, network and input (see clock-window.h).
 */
#include <QCoreApplication>
#include <QDateTime>
#include <QImage>
#include <QMouseEvent>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QTextStream>
#include <QTouchEvent>

#include <aember-clock/clock-window.h>

namespace aember::clock {

namespace {

constexpr int kWeatherEveryMs = 15 * 60 * 1000;
constexpr int kWeatherRetryMs = 60 * 1000;
constexpr int kWeatherTimeoutMs = 15 * 1000;
constexpr int kWifiScanMs = 4000;
constexpr int kWifiJoinWaitTicks = 30;  // seconds to wait for COMPLETED
/// Online: the screenshot waits this many ticks for the weather at most.
constexpr int kScreenshotWaitTicks = 10;
constexpr int kFleetPollTicks = 10;       // aember-auth's status, every 10 s
constexpr int kFleetScreenPollTicks = 2;  // ... every 2 s on the Fleet screen
constexpr int kPhoneRetryTicks = 30;      // reconnect to the saved phone

void Log(const QString& message) {
  QTextStream{stdout} << "aember-clock: " << message << Qt::endl;
}

}  // namespace

ClockWindow::ClockWindow(WindowOptions options)
    : options_{std::move(options)},
      model_{LoadSettings(options_.settings_path)} {
  if (!options_.now) {
    options_.now = [] { return QDateTime::currentSecsSinceEpoch(); };
  }
  if (!options_.bluetooth_bus.isEmpty()) {
    bluez_ = std::make_unique<BluezClient>(options_.bluetooth_bus);
  }
  tick_.setSingleShot(true);
  connect(&tick_, &QTimer::timeout, this, [this] {
    Tick();
    ScheduleTick();
  });
  weather_timer_.setSingleShot(true);
  connect(&weather_timer_, &QTimer::timeout, this, [this] { FetchWeather(); });

  Log(QStringLiteral("city %1, alarm %2 %3")
          .arg(QString::fromLatin1(Cities()[model_.settings().city].name),
               FormatTime(model_.settings().alarm_hour,
                          model_.settings().alarm_minute,
                          true),
               model_.settings().alarm_enabled ? QStringLiteral("on")
                                               : QStringLiteral("off")));
  Log(backlight_.available()
          ? QStringLiteral("backlight %1").arg(backlight_.device())
          : QStringLiteral("no backlight in sysfs: brightness is fixed"));
  if (options_.offline) {
    model_.SetWeatherStatus(QStringLiteral("Offline"));
  } else {
    FetchWeather();
  }
  model_.Apply(options_.start, options_.now());
  Tick();
  ScheduleTick();
}

ClockWindow::~ClockWindow() {
  if (reply_) {
    reply_->disconnect(this);
    reply_->abort();
  }
}

void ClockWindow::ScheduleTick() {
  // Just after the next full second, so the seconds never skip.
  const qint64 ms = QDateTime::currentMSecsSinceEpoch() % 1000;
  tick_.start(static_cast<int>(1000 - ms + 5));
}

void ClockWindow::Tick() {
  ++ticks_;
  if (model_.Tick(options_.now())) Log(QStringLiteral("alarm ringing"));
  const bool on_fleet = model_.view().screen == Screen::kFleet;
  if (ticks_ % (on_fleet ? kFleetScreenPollTicks : kFleetPollTicks) == 1) {
    model_.SetFleet(ParseFleetStatus(QueryFleetStatus(options_.fleet_socket)));
  }
  backlight_.Set(model_.BacklightPercentAt(options_.now()));
  UpdateSound();
  UpdateBluetooth();
  if (wifi_check_ticks_ > 0) {
    if (--wifi_check_ticks_ == 0) {
      model_.SetWifiStatus(QStringLiteral("Not connected: check the password"));
    }
    CheckWifi();
  }
  update();
  const bool ready = options_.offline ||
                     model_.view().weather_status.isEmpty() ||
                     ticks_ >= kScreenshotWaitTicks;
  if (!options_.screenshot.isEmpty() && !screenshot_done_ && ready) {
    screenshot_done_ = true;
    const QSize shot = !options_.screenshot_size.isEmpty()
                           ? options_.screenshot_size
                       : !size().isEmpty() ? size()
                                           : QSize{800, 480};
    const bool ok = Render(shot).save(options_.screenshot, "PNG");
    Log(QStringLiteral("screenshot %1: %2")
            .arg(options_.screenshot, ok ? "ok" : "FAILED"));
    // Queued: the first tick runs in the constructor, before exec(), where
    // exit() would be lost and --quit would hang.
    if (options_.quit_after_screenshot) {
      QTimer::singleShot(0, qApp, [ok] { QCoreApplication::exit(ok ? 0 : 1); });
    }
  }
}

void ClockWindow::FetchWeather() {
  if (options_.offline) return;
  if (reply_) {
    reply_->disconnect(this);
    reply_->abort();
  }
  const City& city = Cities()[model_.settings().city];
  QNetworkRequest request{
      WeatherUrl(city.latitude, city.longitude, TlsAvailable())};
  request.setTransferTimeout(kWeatherTimeoutMs);
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("aember-clock"));
  reply_ = network_.get(request);
  QNetworkReply* reply = reply_;
  connect(reply, &QNetworkReply::finished, this, [this, reply] {
    reply->deleteLater();
    const QString error = reply->error() == QNetworkReply::NoError
                              ? QString{}
                              : reply->errorString();
    OnWeatherReply(error.isEmpty() ? reply->readAll() : QByteArray{}, error);
  });
}

void ClockWindow::OnWeatherReply(const QByteArray& body, const QString& error) {
  if (!error.isEmpty()) {
    Log(QStringLiteral("weather: %1").arg(error));
    model_.SetWeatherStatus(QStringLiteral("No internet: weather later"));
    weather_timer_.start(kWeatherRetryMs);
  } else if (auto w = ParseWeather(body)) {
    Log(QStringLiteral("weather: %1°C, %2, %3")
            .arg(w->temperature_c)
            .arg(Describe(w->code), w->timezone));
    model_.SetWeather(*w);
    weather_timer_.start(kWeatherEveryMs);
  } else {
    Log(QStringLiteral("weather: unexpected answer"));
    model_.SetWeatherStatus(QStringLiteral("Weather unavailable"));
    weather_timer_.start(kWeatherRetryMs);
  }
  update();
}

void ClockWindow::Handle(const ClockModel::Effect& effect) {
  if (effect.save_settings &&
      !SaveSettings(options_.settings_path, model_.settings())) {
    Log(QStringLiteral("could not save %1").arg(options_.settings_path));
  }
  if (effect.fetch_weather) FetchWeather();
  if (effect.wifi_scan) ScanWifi();
  if (effect.wifi_join) JoinWifi(*effect.wifi_join);
  if (bluez_) {
    if (effect.bt_scan) bluez_->Scan(*effect.bt_scan);
    if (!effect.bt_pair.isEmpty()) bluez_->Pair(effect.bt_pair);
    if (!effect.bt_connect.isEmpty()) bluez_->Connect(effect.bt_connect);
    if (effect.bt_confirm) bluez_->Confirm(*effect.bt_confirm);
    if (!effect.bt_forget.isEmpty()) {
      Log(QStringLiteral("bluetooth: forget %1").arg(effect.bt_forget));
      bluez_->Forget(effect.bt_forget);
    }
  }
  if (effect.repaint) update();
}

void ClockWindow::UpdateBluetooth() {
  if (!bluez_) return;
  const BtState state = bluez_->State();
  const BtState before = model_.view().bt;
  if (state.network != before.network) {
    Log(state.network.isEmpty()
            ? QStringLiteral("bluetooth: phone's internet gone")
            : QStringLiteral("bluetooth: internet through %1 (%2)")
                  .arg(state.network_name, state.network));
  }
  if (model_.SetBluetooth(state) &&
      !SaveSettings(options_.settings_path, model_.settings())) {
    Log(QStringLiteral("could not save %1").arg(options_.settings_path));
  }
  // The saved phone: use its internet again whenever it is gone (the
  // phone came back, tethering switched on again).
  const QString& phone = model_.settings().phone;
  if (!phone.isEmpty() && state.available && state.network.isEmpty() &&
      ticks_ % kPhoneRetryTicks == 2) {
    bluez_->Connect(phone);
  }
}

void ClockWindow::ScanWifi() {
  CheckWifi();
  if (options_.offline || !wpa_.Request(QStringLiteral("SCAN"))) {
    model_.SetWifiStatus(QStringLiteral("Wi-Fi is not available"));
    return;
  }
  // Results take a few seconds (FAIL-BUSY: a scan runs already, fine too).
  QTimer::singleShot(kWifiScanMs, this, [this] {
    const auto results = wpa_.Request(QStringLiteral("SCAN_RESULTS"));
    model_.SetWifiNetworks(results ? ParseScanResults(*results)
                                   : std::vector<WifiNetwork>{});
    model_.SetWifiStatus(results ? QString{}
                                 : QStringLiteral("Wi-Fi is not available"));
    update();
  });
}

void ClockWindow::JoinWifi(const WifiNetwork& network) {
  const QString error = wpa_.Join(network, model_.view().password);
  Log(QStringLiteral("wifi: join %1: %2")
          .arg(network.ssid, error.isEmpty() ? QStringLiteral("ok") : error));
  model_.WifiJoined(error.isEmpty()
                        ? QStringLiteral("Connecting to %1").arg(network.ssid)
                        : error);
  joining_ = error.isEmpty() ? network.ssid : QString{};
  wifi_check_ticks_ = error.isEmpty() ? kWifiJoinWaitTicks : 0;
  update();
}

void ClockWindow::CheckWifi() {
  if (options_.offline) return;
  const auto status = wpa_.Request(QStringLiteral("STATUS"));
  const QString ssid =
      status ? ConnectedSsid(*status).value_or(QString{}) : QString{};
  model_.SetWifiConnected(ssid);
  if (wifi_check_ticks_ > 0 && !joining_.isEmpty() && ssid == joining_) {
    model_.SetWifiStatus(QStringLiteral("Connected to %1").arg(ssid));
    wifi_check_ticks_ = 0;
    weather_timer_.start(kWeatherRetryMs);  // DHCP first, then the weather
  }
}

void ClockWindow::TapAt(QPointF pos) {
  Handle(model_.Tap(pos, QSizeF{size()}, options_.now()));
  // Light up at once (a tap at night), not at the next tick; Snooze and
  // Stop silence it at once too.
  backlight_.Set(model_.BacklightPercentAt(options_.now()));
  UpdateSound();
}

void ClockWindow::UpdateSound() {
  if (model_.ringing() && !sound_.playing()) {
    sound_.Start();
  } else if (!model_.ringing() && sound_.playing()) {
    sound_.Stop();
  }
}

void ClockWindow::mousePressEvent(QMouseEvent* event) {
  TapAt(event->position());
  event->accept();
}

void ClockWindow::touchEvent(QTouchEvent* event) {
  if (event->type() == QEvent::TouchBegin && !event->points().isEmpty()) {
    TapAt(event->points().first().position());
  }
  event->accept();
}

QImage ClockWindow::Render(QSize size) const {
  QImage image{size, QImage::Format_RGB32};
  QPainter painter{&image};
  Paint(painter, size, model_.view());
  return image;
}

void ClockWindow::paintEvent(QPaintEvent* /*event*/) {
  QPainter painter{this};
  Paint(painter, size(), model_.view());
}

}  // namespace aember::clock
