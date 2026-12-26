#pragma once

#include <QString>

#include <aember-clock/settings.h>

namespace aember::clock {

/// Night (22:00 until the alarm, or 07:00 without one), in percent.
inline constexpr int kNightPercent = 5;
/// How long a tap lights the screen up at night.
inline constexpr int kWakeS = 30;

/// The backlight for @p minute_of_day (local): the setting by day; dimmed
/// at night when night_dim is on, unless the alarm rings or the screen was
/// tapped kWakeS ago or less. Pure.
int BacklightPercent(const Settings& s, int minute_of_day, bool ringing,
                     bool recently_tapped);

/// The screen's backlight in sysfs (/sys/class/backlight/<first>/): the
/// pwm-backlight of the aember-pwm-backlight overlay. Without one (QEMU,
/// a PC) Set() does nothing.
class Backlight {
 public:
  explicit Backlight(const QString& class_dir = "/sys/class/backlight");

  [[nodiscard]] bool available() const { return max_ > 0; }
  [[nodiscard]] const QString& device() const { return dir_; }

  /// Writes the level for @p percent if it differs from the last one.
  void Set(int percent);

 private:
  QString dir_;
  int max_ = 0;
  int last_ = -1;
};

}  // namespace aember::clock
