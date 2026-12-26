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
  return Apply(HitTest(view(), size, pos), utc_s);
}

ClockModel::Effect ClockModel::Apply(Action action, qint64 utc_s) {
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
      screen_ = Screen::kClock;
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

View ClockModel::view() const {
  View v;
  v.screen = screen_;
  v.settings = settings_;
  v.weather = weather_;
  v.weather_status = weather_status_;
  v.local_s = LocalSeconds(utc_s_);
  v.ringing = alarm_.ringing();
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
