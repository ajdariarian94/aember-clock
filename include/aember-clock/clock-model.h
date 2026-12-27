/**
 * @file clock-model.h
 * @brief The clock's state and what taps and seconds do to it. No Qt
 *        widgets, no network, no timers: the window feeds it, tests too.
 */
#pragma once

#include <QPointF>
#include <QSizeF>
#include <QString>
#include <optional>

#include <aember-clock/alarm.h>
#include <aember-clock/settings.h>
#include <aember-clock/ui.h>
#include <aember-clock/weather.h>

namespace aember::clock {

class ClockModel {
 public:
  /// Back to the clock face after this long without a tap.
  static constexpr qint64 kIdleBackS = 60;

  explicit ClockModel(Settings settings = {});

  struct Effect {
    bool repaint = false;
    bool save_settings = false;  ///< the settings changed: write them
    bool fetch_weather = false;  ///< the city changed: ask again
    bool wifi_scan = false;      ///< the Wi-Fi list opened or Rescan
    /// Join this network with View::password (Join on the keyboard).
    std::optional<WifiNetwork> wifi_join;
    std::optional<bool> bt_scan;     ///< discovery on or off
    QString bt_pair;                 ///< pair with this device (its path)
    QString bt_connect;              ///< use this paired phone (address)
    std::optional<bool> bt_confirm;  ///< the answer to the passkey
    QString bt_forget;               ///< unpair this phone (address)
  };

  /// A tap (or click) at @p pos on a frame of @p size.
  Effect Tap(QPointF pos, QSizeF size, qint64 utc_s);
  /// @p arg: Button::arg (the network for kWifiPick, the character for
  /// kKey).
  Effect Apply(Action action, qint64 utc_s, int arg = -1);

  /// Once a second. Returns true when the alarm starts ringing.
  bool Tick(qint64 utc_s);

  void SetWeather(const Weather& weather);
  void SetWeatherStatus(const QString& status);
  void SetWifiNetworks(std::vector<WifiNetwork> networks);
  void SetWifiStatus(const QString& status);
  void SetWifiConnected(const QString& ssid);
  /// After a join: back to the list (the password is forgotten).
  void WifiJoined(const QString& status);
  void SetFleet(const FleetStatus& status);
  /// Bluetooth's state. True when the settings changed (the phone whose
  /// internet came up is saved, to reconnect to): save them.
  bool SetBluetooth(const BtState& state);

  /// UTC plus the place's offset: the weather service's (DST included)
  /// once known, the city's standard offset before.
  [[nodiscard]] qint64 LocalSeconds(qint64 utc_s) const;

  [[nodiscard]] View view() const;
  [[nodiscard]] const Settings& settings() const { return settings_; }
  [[nodiscard]] bool ringing() const { return alarm_.ringing(); }
  /// The backlight now, in percent (BacklightPercent).
  [[nodiscard]] int BacklightPercentAt(qint64 utc_s) const;

 private:
  Settings settings_;
  Screen screen_ = Screen::kClock;
  Alarm alarm_;
  std::optional<Weather> weather_;
  QString weather_status_;
  qint64 utc_s_ = 0;
  qint64 last_tap_s_ = 0;
  std::vector<WifiNetwork> wifi_networks_;
  QString wifi_status_;
  QString wifi_connected_;
  int wifi_selected_ = -1;
  QString password_;
  Keys keys_ = Keys::kLower;
  FleetStatus fleet_;
  BtState bt_;
};

}  // namespace aember::clock
