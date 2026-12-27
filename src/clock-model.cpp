/**
 * @file clock-model.cpp
 * @brief Taps and ticks (see clock-model.h).
 */
#include <algorithm>

#include <aember-clock/backlight.h>
#include <aember-clock/clock-model.h>

namespace aember::clock {

ClockModel::ClockModel(Settings settings)
    : settings_{Normalized(settings)},
      weather_status_{QStringLiteral("Loading weather")} {}

qint64 ClockModel::LocalSeconds(qint64 utc_s) const {
  const qint64 offset =
      weather_
          ? weather_->utc_offset_s
          : static_cast<qint64>(Cities()[settings_.city].utc_offset_min) * 60;
  return utc_s + offset;
}

ClockModel::Effect ClockModel::Tap(QPointF pos, QSizeF size, qint64 utc_s) {
  last_tap_s_ = utc_s;
  const auto button = HitButton(view(), size, pos);
  if (!button) return {};
  return Apply(button->action, utc_s, button->arg);
}

ClockModel::Effect ClockModel::Apply(Action action, qint64 utc_s, int arg) {
  last_tap_s_ = utc_s;
  Effect e;
  const int cities = static_cast<int>(Cities().size());
  const auto changed = [&] {
    e.repaint = true;
    e.save_settings = true;
  };
  switch (action) {
    case Action::kNone:
      return e;
    case Action::kOpenAlarm:
      screen_ = Screen::kAlarm;
      break;
    case Action::kOpenSettings:
      screen_ = Screen::kSettings;
      break;
    case Action::kBack:
      // The Wi-Fi screens go back one step; the others to the clock.
      if (screen_ == Screen::kBluetooth && bt_.scanning) e.bt_scan = false;
      screen_ = screen_ == Screen::kWifiPassword ? Screen::kWifi
                : screen_ == Screen::kWifi || screen_ == Screen::kFleet ||
                        screen_ == Screen::kBluetooth
                    ? Screen::kSettings
                    : Screen::kClock;
      password_.clear();
      break;
    case Action::kOpenFleet:
      screen_ = Screen::kFleet;
      break;
    case Action::kOpenBluetooth:
      screen_ = Screen::kBluetooth;
      // A saved phone reconnects by itself: scan only to find a new one.
      if (settings_.phone.isEmpty() && bt_.available) e.bt_scan = true;
      break;
    case Action::kBtScan:
      e.bt_scan = !bt_.scanning;
      break;
    case Action::kBtPick: {
      if (arg < 0 || arg >= static_cast<int>(bt_.devices.size())) return e;
      const BtDevice& d = bt_.devices[static_cast<size_t>(arg)];
      if (d.online) return e;
      if (d.paired) {
        e.bt_connect = d.address;
      } else {
        e.bt_pair = d.path;
      }
      if (bt_.scanning) e.bt_scan = false;
      break;
    }
    case Action::kBtConfirm:
    case Action::kBtReject:
      if (!bt_.passkey) return e;
      e.bt_confirm = action == Action::kBtConfirm;
      bt_.passkey.reset();
      break;
    case Action::kBtForget:
      if (settings_.phone.isEmpty()) return e;
      e.bt_forget = settings_.phone;
      settings_.phone.clear();
      changed();
      break;
    case Action::kOpenWifi:
    case Action::kWifiRescan:
      screen_ = Screen::kWifi;
      wifi_status_ = QStringLiteral("Scanning");
      e.wifi_scan = true;
      break;
    case Action::kWifiPick: {
      if (arg < 0 || arg >= static_cast<int>(wifi_networks_.size())) return e;
      wifi_selected_ = arg;
      password_.clear();
      keys_ = Keys::kLower;
      const WifiNetwork& w = wifi_networks_[static_cast<size_t>(arg)];
      if (w.secured) {
        wifi_status_.clear();
        screen_ = Screen::kWifiPassword;
      } else {
        wifi_status_ = QStringLiteral("Connecting to %1").arg(w.ssid);
        e.wifi_join = w;
      }
      break;
    }
    case Action::kKey:
      if (arg <= 0 || password_.size() >= 63) return e;
      password_ += QChar(arg);
      if (keys_ == Keys::kUpper) keys_ = Keys::kLower;  // one capital
      break;
    case Action::kKeyBackspace:
      password_.chop(1);
      break;
    case Action::kKeyShift:
      keys_ = keys_ == Keys::kUpper ? Keys::kLower : Keys::kUpper;
      break;
    case Action::kKeySymbols:
      keys_ = keys_ == Keys::kSymbols ? Keys::kLower : Keys::kSymbols;
      break;
    case Action::kWifiJoin:
      if (wifi_selected_ < 0 ||
          wifi_selected_ >= static_cast<int>(wifi_networks_.size())) {
        return e;
      }
      if (password_.size() < 8) {
        wifi_status_ = QStringLiteral("At least 8 characters");
        break;
      }
      wifi_status_ = QStringLiteral("Connecting");
      e.wifi_join = wifi_networks_[static_cast<size_t>(wifi_selected_)];
      break;
    case Action::kHourUp:
      settings_.alarm_hour = (settings_.alarm_hour + 1) % 24;
      changed();
      break;
    case Action::kHourDown:
      settings_.alarm_hour = (settings_.alarm_hour + 23) % 24;
      changed();
      break;
    case Action::kMinuteUp:
      settings_.alarm_minute = (settings_.alarm_minute + 5) / 5 * 5 % 60;
      changed();
      break;
    case Action::kMinuteDown:
      settings_.alarm_minute = ((settings_.alarm_minute + 59) / 5 * 5) % 60;
      changed();
      break;
    case Action::kAlarmToggle:
      settings_.alarm_enabled = !settings_.alarm_enabled;
      changed();
      break;
    case Action::kFormatToggle:
      settings_.use_24h = !settings_.use_24h;
      changed();
      break;
    case Action::kBrightnessDown:
    case Action::kBrightnessUp:
      settings_.brightness = std::clamp(
          settings_.brightness + (action == Action::kBrightnessUp ? 10 : -10),
          10,
          100);
      changed();
      break;
    case Action::kNightDimToggle:
      settings_.night_dim = !settings_.night_dim;
      changed();
      break;
    case Action::kCityPrev:
    case Action::kCityNext:
      settings_.city =
          (settings_.city + (action == Action::kCityNext ? 1 : cities - 1)) %
          cities;
      weather_.reset();
      weather_status_ = QStringLiteral("Loading weather");
      changed();
      e.fetch_weather = true;
      break;
    case Action::kSnooze:
      alarm_.Snooze(settings_, LocalSeconds(utc_s));
      break;
    case Action::kStop:
      alarm_.Stop();
      break;
  }
  e.repaint = true;
  return e;
}

bool ClockModel::Tick(qint64 utc_s) {
  utc_s_ = utc_s;
  if (screen_ != Screen::kClock && utc_s - last_tap_s_ >= kIdleBackS) {
    screen_ = Screen::kClock;
    password_.clear();
  }
  return alarm_.Tick(settings_, LocalSeconds(utc_s));
}

void ClockModel::SetWeather(const Weather& weather) {
  weather_ = weather;
  weather_status_.clear();
}

void ClockModel::SetWeatherStatus(const QString& status) {
  weather_status_ = status;
}

void ClockModel::SetWifiNetworks(std::vector<WifiNetwork> networks) {
  wifi_networks_ = std::move(networks);
  wifi_selected_ = -1;
  if (screen_ == Screen::kWifiPassword) screen_ = Screen::kWifi;
}

void ClockModel::SetWifiStatus(const QString& status) {
  wifi_status_ = status;
}

void ClockModel::SetWifiConnected(const QString& ssid) {
  wifi_connected_ = ssid;
}

void ClockModel::WifiJoined(const QString& status) {
  wifi_status_ = status;
  password_.clear();
  if (screen_ == Screen::kWifiPassword) screen_ = Screen::kWifi;
}

void ClockModel::SetFleet(const FleetStatus& status) {
  fleet_ = status;
}

bool ClockModel::SetBluetooth(const BtState& state) {
  bt_ = state;
  if (state.network.isEmpty() ||
      state.network.compare(settings_.phone, Qt::CaseInsensitive) == 0) {
    return false;
  }
  settings_.phone = state.network.toUpper();
  return true;
}

View ClockModel::view() const {
  View v;
  v.screen = screen_;
  v.settings = settings_;
  v.weather = weather_;
  v.weather_status = weather_status_;
  v.local_s = LocalSeconds(utc_s_);
  v.ringing = alarm_.ringing();
  v.wifi_networks = wifi_networks_;
  v.wifi_status = wifi_status_;
  v.wifi_connected = wifi_connected_;
  v.wifi_selected = wifi_selected_;
  v.password = password_;
  v.keys = keys_;
  v.fleet = fleet_;
  v.bt = bt_;
  v.snoozed_until = alarm_.snoozed_until();
  return v;
}

int ClockModel::BacklightPercentAt(qint64 utc_s) const {
  return BacklightPercent(settings_,
                          MinuteOfDay(LocalSeconds(utc_s)),
                          alarm_.ringing(),
                          utc_s - last_tap_s_ <= kWakeS);
}

}  // namespace aember::clock
