#include <QDir>
#include <QFile>
#include <algorithm>

#include <aember-clock/backlight.h>

namespace aember::clock {

int BacklightPercent(const Settings& s, int minute_of_day, bool ringing,
                     bool recently_tapped) {
  if (!s.night_dim || ringing || recently_tapped) return s.brightness;
  constexpr int kNightStart = 22 * 60;
  const int morning =
      s.alarm_enabled ? s.alarm_hour * 60 + s.alarm_minute : 7 * 60;
  // Usually the night runs over midnight (22:00 to a morning alarm); an
  // alarm set after 22:00 makes it the short stretch in between.
  const bool night =
      morning < kNightStart
          ? (minute_of_day >= kNightStart || minute_of_day < morning)
          : (minute_of_day >= kNightStart && minute_of_day < morning);
  return night ? std::min(kNightPercent, s.brightness) : s.brightness;
}

namespace {

int ReadInt(const QString& path) {
  QFile f{path};
  if (!f.open(QIODevice::ReadOnly)) return 0;
  return f.readAll().trimmed().toInt();
}

}  // namespace

Backlight::Backlight(const QString& class_dir) {
  const QStringList entries = QDir{class_dir}.entryList(
      QDir::Dirs | QDir::NoDotAndDotDot | QDir::System, QDir::Name);
  for (const QString& e : entries) {
    const QString dir = class_dir + '/' + e;
    if (const int max = ReadInt(dir + "/max_brightness"); max > 0) {
      dir_ = dir;
      max_ = max;
      return;
    }
  }
}

void Backlight::Set(int percent) {
  if (!available()) return;
  const int level =
      std::clamp((max_ * std::clamp(percent, 0, 100) + 50) / 100, 1, max_);
  if (level == last_) return;
  QFile f{dir_ + "/brightness"};
  if (f.open(QIODevice::WriteOnly) && f.write(QByteArray::number(level)) > 0) {
    last_ = level;
  }
}

}  // namespace aember::clock
