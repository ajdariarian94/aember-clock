/**
 * @file alarm.h
 * @brief When the alarm rings, snoozes and stops: pure, on local seconds.
 */
#pragma once

#include <QtGlobal>
#include <optional>

#include <aember-clock/settings.h>

namespace aember::clock {

class Alarm {
 public:
  /// A ringing alarm nobody touches stops by itself after this long.
  static constexpr qint64 kAutoStopS = 20 * 60;

  /// Called about once a second with the local time (seconds since the
  /// epoch, shifted by the UTC offset). Returns true when the alarm starts
  /// ringing on this tick: at the set minute (once per minute) or when a
  /// snooze ends. Turning the alarm off drops a pending snooze.
  bool Tick(const Settings& settings, qint64 local_s);

  /// Silences it and rings again in settings.snooze_minutes.
  void Snooze(const Settings& settings, qint64 local_s);

  /// Silences it until the next day's alarm (drops a pending snooze).
  void Stop();

  [[nodiscard]] bool ringing() const { return ringing_; }
  [[nodiscard]] std::optional<qint64> snoozed_until() const {
    return snooze_until_;
  }

 private:
  bool ringing_ = false;
  qint64 ring_started_ = 0;
  std::optional<qint64> snooze_until_;
  qint64 last_fired_minute_ = -1;
};

/// Seconds-of-day helpers (floor division, also for times before 1970).
qint64 MinuteOf(qint64 local_s);
int MinuteOfDay(qint64 local_s);

}  // namespace aember::clock
