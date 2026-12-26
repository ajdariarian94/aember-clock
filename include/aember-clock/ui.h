/**
 * @file ui.h
 * @brief The screens: what is shown (View), where the buttons are, and the
 *        drawing. All pure: a View and a size in, pixels or an Action out.
 */
#pragma once

#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QString>
#include <optional>
#include <vector>

#include <aember-clock/settings.h>
#include <aember-clock/weather.h>

namespace aember::clock {

enum class Screen { kClock, kAlarm, kSettings };

enum class Action {
  kNone,
  kOpenAlarm,
  kOpenSettings,
  kBack,
  kHourUp,
  kHourDown,
  kMinuteUp,
  kMinuteDown,
  kAlarmToggle,
  kFormatToggle,
  kCityPrev,
  kCityNext,
  kBrightnessDown,
  kBrightnessUp,
  kNightDimToggle,
  kSnooze,
  kStop,
};

/// Everything one frame shows.
struct View {
  Screen screen = Screen::kClock;
  Settings settings;
  std::optional<Weather> weather;
  QString weather_status;  ///< shown while there is no weather
  qint64 local_s = 0;      ///< local time, seconds since the epoch
  bool ringing = false;
  std::optional<qint64> snoozed_until;  ///< local seconds
};

struct Button {
  QRectF rect;
  Action action = Action::kNone;
  QString label;
  bool primary = false;  ///< filled in the accent colour
};

/// The buttons of @p view's screen at @p size (while ringing: only Snooze
/// and Stop). Paint draws exactly these; HitTest uses them.
std::vector<Button> Buttons(const View& view, QSizeF size);

/// The action under @p pos, kNone outside every button.
Action HitTest(const View& view, QSizeF size, QPointF pos);

/// "07:05" or "7:05 AM".
QString FormatTime(int hour, int minute, bool use_24h);

/// Draws one frame. Scales with the frame (tested at 320x240 to 1920x1080).
void Paint(QPainter& painter, QSize size, const View& view);

}  // namespace aember::clock
