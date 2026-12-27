/**
 * @file settings.cpp
 * @brief Settings as JSON (see settings.h).
 */
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>
#include <array>

#include <aember-clock/settings.h>

namespace aember::clock {

namespace {

constexpr std::array kCities{
    City{"Nuremberg", 49.4521, 11.0767, 60},
    City{"Berlin", 52.5200, 13.4050, 60},
    City{"Munich", 48.1351, 11.5820, 60},
    City{"Vienna", 48.2082, 16.3738, 60},
    City{"Zurich", 47.3769, 8.5417, 60},
    City{"Prishtina", 42.6629, 21.1655, 60},
    City{"Tirana", 41.3275, 19.8187, 60},
    City{"London", 51.5072, -0.1276, 0},
    City{"New York", 40.7128, -74.0060, -300},
    City{"Tokyo", 35.6762, 139.6503, 540},
};

int Int(const QJsonObject& o, const char* key, int fallback) {
  const QJsonValue v = o.value(QLatin1String(key));
  return v.isDouble() ? v.toInt() : fallback;
}

bool Bool(const QJsonObject& o, const char* key, bool fallback) {
  const QJsonValue v = o.value(QLatin1String(key));
  return v.isBool() ? v.toBool() : fallback;
}

}  // namespace

std::span<const City> Cities() {
  return kCities;
}

Settings Normalized(Settings s) {
  const int n = static_cast<int>(kCities.size());
  if (s.city < 0 || s.city >= n) s.city = 0;
  s.alarm_hour = std::clamp(s.alarm_hour, 0, 23);
  s.alarm_minute = std::clamp(s.alarm_minute, 0, 59);
  s.snooze_minutes = std::clamp(s.snooze_minutes, 1, 30);
  s.brightness = std::clamp((s.brightness + 5) / 10 * 10, 10, 100);
  static const QRegularExpression address{
      QStringLiteral("^([0-9A-F]{2}:){5}[0-9A-F]{2}$")};
  s.phone = s.phone.toUpper();
  if (!address.match(s.phone).hasMatch()) s.phone.clear();
  return s;
}

QByteArray ToJson(const Settings& s) {
  QJsonObject o;
  o[QLatin1String("version")] = 1;
  o[QLatin1String("city")] = QString::fromLatin1(kCities.at(s.city).name);
  o[QLatin1String("use_24h")] = s.use_24h;
  o[QLatin1String("alarm_enabled")] = s.alarm_enabled;
  o[QLatin1String("alarm_hour")] = s.alarm_hour;
  o[QLatin1String("alarm_minute")] = s.alarm_minute;
  o[QLatin1String("snooze_minutes")] = s.snooze_minutes;
  o[QLatin1String("brightness")] = s.brightness;
  o[QLatin1String("night_dim")] = s.night_dim;
  if (!s.phone.isEmpty()) o[QLatin1String("phone")] = s.phone;
  return QJsonDocument{o}.toJson(QJsonDocument::Indented);
}

std::optional<Settings> SettingsFromJson(const QByteArray& json) {
  QJsonParseError error{};
  const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
  if (error.error != QJsonParseError::NoError || !doc.isObject()) return {};
  const QJsonObject o = doc.object();
  Settings s;
  // The city by name: the list may grow or be reordered between versions.
  const QString city = o.value(QLatin1String("city")).toString();
  for (std::size_t i = 0; i < kCities.size(); ++i) {
    if (city == QLatin1String(kCities.at(i).name)) {
      s.city = static_cast<int>(i);
    }
  }
  s.use_24h = Bool(o, "use_24h", s.use_24h);
  s.alarm_enabled = Bool(o, "alarm_enabled", s.alarm_enabled);
  s.alarm_hour = Int(o, "alarm_hour", s.alarm_hour);
  s.alarm_minute = Int(o, "alarm_minute", s.alarm_minute);
  s.snooze_minutes = Int(o, "snooze_minutes", s.snooze_minutes);
  s.brightness = Int(o, "brightness", s.brightness);
  s.night_dim = Bool(o, "night_dim", s.night_dim);
  s.phone = o.value(QLatin1String("phone")).toString();
  return Normalized(s);
}

Settings LoadSettings(const QString& path) {
  QFile f{path};
  if (!f.open(QIODevice::ReadOnly)) return {};
  return SettingsFromJson(f.readAll()).value_or(Settings{});
}

bool SaveSettings(const QString& path, const Settings& s) {
  QDir{}.mkpath(QFileInfo{path}.absolutePath());
  QSaveFile f{path};
  if (!f.open(QIODevice::WriteOnly)) return false;
  f.write(ToJson(s));
  return f.commit();
}

}  // namespace aember::clock
