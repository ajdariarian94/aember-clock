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

#include <aember-clock/bluetooth.h>
#include <aember-clock/fleet.h>
#include <aember-clock/settings.h>
#include <aember-clock/weather.h>
#include <aember-clock/wifi.h>

namespace aember::clock {

enum class Screen {
  kClock,
  kAlarm,
  kSettings,
  kWifi,
  kWifiPassword,
  kFleet,
  kBluetooth,
};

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
  kOpenWifi,  ///< the network list (scans)
  kWifiRescan,
  kWifiPick,  ///< Button::arg: the index in View::wifi_networks
  kKey,       ///< Button::arg: the character (Unicode)
  kKeyBackspace,
  kKeyShift,    ///< capitals for one letter
  kKeySymbols,  ///< letters <-> symbols
  kWifiJoin,
  kOpenFleet,      ///< the claim code and the fleet's answer
  kOpenBluetooth,  ///< the phones (scans when no phone is saved)
  kBtScan,         ///< scan on/off
  kBtPick,         ///< Button::arg: the index in View::bt.devices
  kBtConfirm,      ///< the passkey is the same on the phone
  kBtReject,
  kBtForget,  ///< the saved phone
};

/// The on-screen keyboard's layers.
enum class Keys { kLower, kUpper, kSymbols };

/// Everything one frame shows.
struct View {
  Screen screen = Screen::kClock;
  Settings settings;
  std::optional<Weather> weather;
  QString weather_status;  ///< shown while there is no weather
  qint64 local_s = 0;      ///< local time, seconds since the epoch
  bool ringing = false;
  std::optional<qint64> snoozed_until;  ///< local seconds

  std::vector<WifiNetwork> wifi_networks;  ///< strongest first
  QString wifi_status;     ///< "Scanning", an error, "Connected to ..."
  QString wifi_connected;  ///< the network joined, empty if none
  int wifi_selected = -1;  ///< on the password screen
  QString password;
  Keys keys = Keys::kLower;

  FleetStatus fleet;
  BtState bt;
};

struct Button {
  QRectF rect;
  Action action = Action::kNone;
  QString label;
  bool primary = false;  ///< filled in the accent colour
  int arg = -1;          ///< kWifiPick: the network; kKey: the character
  int bars = 0;          ///< kWifiPick: signal strength, 1-4
};

/// The buttons of @p view's screen at @p size (while ringing: only Snooze
/// and Stop). Paint draws exactly these; HitTest uses them.
std::vector<Button> Buttons(const View& view, QSizeF size);

/// The action under @p pos, kNone outside every button.
Action HitTest(const View& view, QSizeF size, QPointF pos);

/// The button under @p pos (its action and arg), if any.
std::optional<Button> HitButton(const View& view, QSizeF size, QPointF pos);

/// Networks the list screen shows (the rest don't fit).
inline constexpr int kWifiRows = 4;
/// Bluetooth devices the list shows.
inline constexpr int kBtRows = 4;

/// "07:05" or "7:05 AM".
QString FormatTime(int hour, int minute, bool use_24h);

/// Draws one frame. Scales with the frame (tested at 320x240 to 1920x1080).
void Paint(QPainter& painter, QSize size, const View& view);

}  // namespace aember::clock
