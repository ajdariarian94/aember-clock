/**
 * @file alarm.cpp
 * @brief The alarm's state machine (see alarm.h).
 */
#include <aember-clock/alarm.h>

namespace aember::clock {

qint64 MinuteOf(qint64 local_s) {
  return local_s >= 0 ? local_s / 60 : -((-local_s + 59) / 60);
}

int MinuteOfDay(qint64 local_s) {
  const qint64 m = MinuteOf(local_s) % (24 * 60);
  return static_cast<int>(m < 0 ? m + 24 * 60 : m);
}

bool Alarm::Tick(const Settings& settings, qint64 local_s) {
  if (!settings.alarm_enabled) {
    snooze_until_.reset();
    ringing_ = false;
    return false;
  }
  if (ringing_) {
    if (local_s - ring_started_ >= kAutoStopS) ringing_ = false;
    return false;
  }
  if (snooze_until_ && local_s >= *snooze_until_) {
    snooze_until_.reset();
    ringing_ = true;
    ring_started_ = local_s;
    return true;
  }
  const qint64 minute = MinuteOf(local_s);
  if (MinuteOfDay(local_s) ==
          settings.alarm_hour * 60 + settings.alarm_minute &&
      minute != last_fired_minute_) {
    last_fired_minute_ = minute;
    snooze_until_.reset();
    ringing_ = true;
    ring_started_ = local_s;
    return true;
  }
  return false;
}

void Alarm::Snooze(const Settings& settings, qint64 local_s) {
  ringing_ = false;
  snooze_until_ = local_s + static_cast<qint64>(settings.snooze_minutes) * 60;
}

void Alarm::Stop() {
  ringing_ = false;
  snooze_until_.reset();
}

}  // namespace aember::clock
