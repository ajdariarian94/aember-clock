/**
 * @file settings.h
 * @brief What the user sets on the touch screen, kept as JSON on the device.
 */
#pragma once

#include <QByteArray>
#include <QString>
#include <optional>
#include <span>

namespace aember::clock {

struct City {
  const char* name;
  double latitude;
  double longitude;
  int utc_offset_min;  ///< standard time, until the weather says otherwise
};

/// The places the settings screen offers (no keyboard on the device).
std::span<const City> Cities();

struct Settings {
  int city = 0;  ///< index into Cities()
  bool use_24h = true;
  bool alarm_enabled = false;
  int alarm_hour = 7;  ///< 0-23
  int alarm_minute = 0;
  int snooze_minutes = 9;
  int brightness = 100;   ///< backlight in percent, 10-100 in steps of 10
  bool night_dim = true;  ///< dim from 22:00 until the alarm (or 07:00)
  QString phone;  ///< Bluetooth address of the phone sharing its internet

  bool operator==(const Settings&) const = default;
};

/// Clamps every field into its range (a hand-edited or old file).
Settings Normalized(Settings s);

QByteArray ToJson(const Settings& s);

/// Lenient: missing or wrong-typed fields keep their defaults, values are
/// normalized; not a JSON object: nullopt.
std::optional<Settings> SettingsFromJson(const QByteArray& json);

/// Reads @p path; a missing or broken file gives the defaults.
Settings LoadSettings(const QString& path);

/// Writes @p path atomically (temporary file + rename).
bool SaveSettings(const QString& path, const Settings& s);

}  // namespace aember::clock
