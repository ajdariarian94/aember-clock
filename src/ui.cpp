/**
 * @file ui.cpp
 * @brief Layout and drawing of the clock's screens (see ui.h).
 */
#include <QDateTime>
#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QLocale>
#include <QPainterPath>
#include <QPolygonF>
#include <QTimeZone>
#include <algorithm>
#include <cmath>
#include <numbers>

#include <aember-clock/ui.h>

namespace aember::clock {

namespace {

const QColor kTop{0x10, 0x14, 0x1c};
const QColor kBottom{0x1c, 0x16, 0x14};
const QColor kPanel{0x24, 0x29, 0x33};
const QColor kText{0xf2, 0xf0, 0xec};
const QColor kDim{0x93, 0x99, 0xa3};
const QColor kAccent{0xff, 0x8a, 0x3d};  // aember orange
const QColor kSun{0xff, 0xc9, 0x4a};
const QColor kCloud{0xc9, 0xd1, 0xdc};
const QColor kRain{0x5d, 0xa9, 0xf6};

/// The layout unit: the frame height, or 0.6 x the width on narrow screens.
double Unit(QSizeF s) {
  return std::min(s.height(), s.width() * 0.6);
}

double Margin(QSizeF s) {
  return Unit(s) * 0.05;
}

QFont Font(QSizeF s, double fraction, bool bold = false) {
  QFont f{QStringLiteral("DejaVu Sans")};
  f.setPixelSize(std::max(8, static_cast<int>(Unit(s) * fraction)));
  f.setBold(bold);
  return f;
}

QDateTime Local(qint64 local_s) {
  return QDateTime::fromSecsSinceEpoch(local_s, QTimeZone::UTC);
}

QString Degrees(double c) {
  return QStringLiteral("%1°").arg(static_cast<int>(std::lround(c)));
}

/// The back button, top right, on the alarm and settings screens.
QRectF BackRect(QSizeF s) {
  const double m = Margin(s);
  const double h = s.height() * 0.15;
  const double w = std::max(s.width() * 0.24, h * 2);
  return {s.width() - m - w, m, w, h};
}

// ---------------------------------------------------------------------------
// Layouts
// ---------------------------------------------------------------------------

std::vector<Button> ClockButtons(QSizeF s) {
  const double m = Margin(s);
  const double h = s.height() * 0.17;
  const double w = (s.width() - 3 * m) / 2;
  const double y = s.height() - m - h;
  return {
      {{m, y, w, h}, Action::kOpenAlarm, QStringLiteral("Alarm"), false},
      {{2 * m + w, y, w, h},
       Action::kOpenSettings,
       QStringLiteral("Settings"),
       false},
  };
}

/// The two digit columns of the alarm screen (hours, minutes).
QRectF AlarmDigits(QSizeF s, int column) {
  const double m = Margin(s);
  const double top = m + s.height() * 0.15 + m;
  const double bottom = s.height() - m - s.height() * 0.17 - m;
  const double w = std::min(s.width() * 0.28, (bottom - top) * 1.2);
  const double gap = s.width() * 0.08;
  const double x0 = (s.width() - 2 * w - gap) / 2;
  return {x0 + column * (w + gap), top, w, bottom - top};
}

std::vector<Button> AlarmButtons(const View& v, QSizeF s) {
  const double m = Margin(s);
  std::vector<Button> b{
      {BackRect(s), Action::kBack, QStringLiteral("Back"), false}};
  const Action up[2] = {Action::kHourUp, Action::kMinuteUp};
  const Action down[2] = {Action::kHourDown, Action::kMinuteDown};
  for (int c = 0; c < 2; ++c) {
    const QRectF col = AlarmDigits(s, c);
    const double bh = col.height() * 0.28;
    b.push_back({{col.left(), col.top(), col.width(), bh}, up[c], {}, false});
    b.push_back(
        {{col.left(), col.bottom() - bh, col.width(), bh}, down[c], {}, false});
  }
  const double h = s.height() * 0.17;
  const bool on = v.settings.alarm_enabled;
  b.push_back({{m, s.height() - m - h, s.width() - 2 * m, h},
               Action::kAlarmToggle,
               on ? QStringLiteral("Alarm on") : QStringLiteral("Alarm off"),
               on});
  return b;
}

/// Row @p i of the settings screen.
constexpr int kSettingsRows = 6;

QRectF SettingsRow(QSizeF s, int i) {
  const double m = Margin(s);
  const double top = m + s.height() * 0.15 + m * 1.5;
  // The rows share what is left above a small footer.
  const double h =
      (s.height() * 0.9 - top - (kSettingsRows - 1) * m * 0.6) / kSettingsRows;
  return {m, top + i * (h + m * 0.6), s.width() - 2 * m, h};
}

std::vector<Button> SettingsButtons(const View& v, QSizeF s) {
  std::vector<Button> b{
      {BackRect(s), Action::kBack, QStringLiteral("Back"), false}};
  const QRectF city = SettingsRow(s, 0);
  const double label = city.width() * 0.3;
  const double arrow = city.height() * 1.2;
  b.push_back({{city.left() + label, city.top(), arrow, city.height()},
               Action::kCityPrev,
               QStringLiteral("<"),
               false});
  b.push_back({{city.right() - arrow, city.top(), arrow, city.height()},
               Action::kCityNext,
               QStringLiteral(">"),
               false});
  const QRectF fmt = SettingsRow(s, 1);
  b.push_back(
      {{fmt.left() + label, fmt.top(), fmt.width() - label, fmt.height()},
       Action::kFormatToggle,
       v.settings.use_24h ? QStringLiteral("24-hour")
                          : QStringLiteral("12-hour"),
       false});
  const QRectF light = SettingsRow(s, 2);
  const double step = light.height() * 1.2;
  b.push_back({{light.left() + label, light.top(), step, light.height()},
               Action::kBrightnessDown,
               QStringLiteral("-"),
               false});
  b.push_back({{light.right() - step, light.top(), step, light.height()},
               Action::kBrightnessUp,
               QStringLiteral("+"),
               false});
  const QRectF night = SettingsRow(s, 3);
  b.push_back({{night.left() + label,
                night.top(),
                night.width() - label,
                night.height()},
               Action::kNightDimToggle,
               v.settings.night_dim ? QStringLiteral("Dim at night")
                                    : QStringLiteral("Always bright"),
               v.settings.night_dim});
  // Internet: Wi-Fi or a phone's over Bluetooth, side by side.
  const QRectF net = SettingsRow(s, 4);
  const double gap = Margin(s) * 0.5;
  const double half = (net.width() - label - gap) / 2;
  b.push_back(
      {{net.left() + label, net.top(), half, net.height()},
       Action::kOpenWifi,
       v.wifi_connected.isEmpty() ? QStringLiteral("Wi-Fi") : v.wifi_connected,
       !v.wifi_connected.isEmpty()});
  b.push_back({{net.left() + label + half + gap, net.top(), half, net.height()},
               Action::kOpenBluetooth,
               BtSummary(v.bt),
               !v.bt.network.isEmpty()});
  const QRectF fleet = SettingsRow(s, 5);
  b.push_back({{fleet.left() + label,
                fleet.top(),
                fleet.width() - label,
                fleet.height()},
               Action::kOpenFleet,
               FleetSummary(v.fleet),
               false});
  return b;
}

// Bluetooth: the phones (kBtRows), Scan or Forget at the bottom; while a
// passkey waits, only Same and Different.
QRectF BtRow(QSizeF s, int i) {
  const double m = Margin(s);
  const double top = m + s.height() * 0.15 + m;
  const double bottom = s.height() - m - s.height() * 0.15 - m;
  const double h = (bottom - top - (kBtRows - 1) * m * 0.5) / kBtRows;
  return {m, top + i * (h + m * 0.5), s.width() - 2 * m, h};
}

QString BtLabel(const BtDevice& d) {
  if (d.online) return QStringLiteral("%1  · internet").arg(d.name);
  if (d.paired) return QStringLiteral("%1  · paired").arg(d.name);
  return d.name;
}

std::vector<Button> BtButtons(const View& v, QSizeF s) {
  const double m = Margin(s);
  const double h = s.height() * 0.17;
  if (v.bt.passkey) {
    const double w = (s.width() - 3 * m) / 2;
    const double y = s.height() - m - h;
    return {
        {{m, y, w, h}, Action::kBtReject, QStringLiteral("Different"), false},
        {{2 * m + w, y, w, h},
         Action::kBtConfirm,
         QStringLiteral("Same"),
         true}};
  }
  std::vector<Button> b{
      {BackRect(s), Action::kBack, QStringLiteral("Back"), false}};
  if (!v.bt.available) return b;
  const int n = std::min(kBtRows, static_cast<int>(v.bt.devices.size()));
  for (int i = 0; i < n; ++i) {
    const BtDevice& d = v.bt.devices[static_cast<size_t>(i)];
    b.push_back({BtRow(s, i), Action::kBtPick, BtLabel(d), d.online, i});
  }
  const double bh = s.height() * 0.15;
  const double w = std::max(s.width() * 0.3, bh * 2.5);
  const bool saved = !v.settings.phone.isEmpty();
  b.push_back({{s.width() - m - w, s.height() - m - bh, w, bh},
               saved ? Action::kBtForget : Action::kBtScan,
               saved           ? QStringLiteral("Forget")
               : v.bt.scanning ? QStringLiteral("Stop")
                               : QStringLiteral("Scan"),
               false});
  return b;
}

std::vector<Button> FleetButtons(QSizeF s) {
  return {{BackRect(s), Action::kBack, QStringLiteral("Back"), false}};
}

// The Wi-Fi list: kWifiRows networks, Rescan at the bottom.
QRectF WifiRow(QSizeF s, int i) {
  const double m = Margin(s);
  const double top = m + s.height() * 0.15 + m;
  const double bottom = s.height() - m - s.height() * 0.15 - m;
  const double h = (bottom - top - (kWifiRows - 1) * m * 0.5) / kWifiRows;
  return {m, top + i * (h + m * 0.5), s.width() - 2 * m, h};
}

int SignalBars(int dbm) {
  return dbm >= -55 ? 4 : dbm >= -65 ? 3 : dbm >= -75 ? 2 : 1;
}

std::vector<Button> WifiButtons(const View& v, QSizeF s) {
  std::vector<Button> b{
      {BackRect(s), Action::kBack, QStringLiteral("Back"), false}};
  const int n = std::min(kWifiRows, static_cast<int>(v.wifi_networks.size()));
  for (int i = 0; i < n; ++i) {
    const WifiNetwork& w = v.wifi_networks[static_cast<size_t>(i)];
    Button row{WifiRow(s, i),
               Action::kWifiPick,
               w.secured ? w.ssid : QStringLiteral("%1  (open)").arg(w.ssid),
               w.ssid == v.wifi_connected,
               i};
    row.bars = SignalBars(w.signal_dbm);
    b.push_back(row);
  }
  const double m = Margin(s);
  const double h = s.height() * 0.15;
  const double w = std::max(s.width() * 0.3, h * 2.5);
  b.push_back({{s.width() - m - w, s.height() - m - h, w, h},
               Action::kWifiRescan,
               QStringLiteral("Rescan"),
               false});
  return b;
}

// The password: a field under the title, then five rows of keys.
QRectF PasswordField(QSizeF s) {
  const double m = Margin(s);
  return {
      m, m + s.height() * 0.15 + m * 0.5, s.width() - 2 * m, s.height() * 0.12};
}

std::vector<Button> KeyboardButtons(const View& v, QSizeF s) {
  std::vector<Button> b{
      {BackRect(s), Action::kBack, QStringLiteral("Back"), false}};
  const double m = Margin(s);
  const QRectF field = PasswordField(s);
  const double top = field.bottom() + m * 0.5;
  const double gap = m * 0.25;
  const double rows = 5;
  const double h = (s.height() - m - top - (rows - 1) * gap) / rows;
  const double cell = (s.width() - 2 * m) / 10;
  const auto key = [&](int row, double col, double cols) {
    return QRectF{
        m + col * cell + gap / 2, top + row * (h + gap), cols * cell - gap, h};
  };
  const bool symbols = v.keys == Keys::kSymbols;
  const bool upper = v.keys == Keys::kUpper;
  const QString lines[3] = {
      QStringLiteral("1234567890"),
      symbols ? QStringLiteral("!#$%&*()-_") : QStringLiteral("qwertyuiop"),
      symbols ? QStringLiteral("+=/\\:;'\"?,") : QStringLiteral("asdfghjkl@"),
  };
  for (int r = 0; r < 3; ++r) {
    for (int c = 0; c < lines[r].size(); ++c) {
      const QChar ch = upper ? lines[r][c].toUpper() : lines[r][c];
      b.push_back({key(r, c, 1), Action::kKey, ch, false, ch.unicode()});
    }
  }
  b.push_back({key(3, 0, 1.5), Action::kKeyShift, QStringLiteral("Aa"), upper});
  const QString last =
      symbols ? QStringLiteral("<>[]{}~") : QStringLiteral("zxcvbnm");
  for (int c = 0; c < last.size(); ++c) {
    const QChar ch = upper ? last[c].toUpper() : last[c];
    b.push_back({key(3, 1.5 + c, 1), Action::kKey, ch, false, ch.unicode()});
  }
  b.push_back(
      {key(3, 8.5, 1.5), Action::kKeyBackspace, QStringLiteral("Del"), false});
  b.push_back({key(4, 0, 2),
               Action::kKeySymbols,
               symbols ? QStringLiteral("abc") : QStringLiteral("?#"),
               false});
  b.push_back({key(4, 2, 1), Action::kKey, QStringLiteral("."), false, '.'});
  b.push_back(
      {key(4, 3, 4), Action::kKey, QStringLiteral("space"), false, ' '});
  b.push_back({key(4, 7, 3), Action::kWifiJoin, QStringLiteral("Join"), true});
  return b;
}

std::vector<Button> RingingButtons(const View& v, QSizeF s) {
  const double m = Margin(s);
  const double h = s.height() * 0.24;
  const double y = s.height() - m - h;
  const double snooze = (s.width() - 3 * m) * 0.6;
  return {
      {{m, y, snooze, h},
       Action::kSnooze,
       QStringLiteral("Snooze %1 min").arg(v.settings.snooze_minutes),
       true},
      {{2 * m + snooze, y, s.width() - 3 * m - snooze, h},
       Action::kStop,
       QStringLiteral("Stop"),
       false},
  };
}

// ---------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------

void Background(QPainter& p, QSizeF s, bool ringing, bool flash) {
  QLinearGradient g{0, 0, 0, s.height()};
  if (ringing) {
    g.setColorAt(0, flash ? kAccent : kAccent.darker(160));
    g.setColorAt(1, kBottom);
  } else {
    g.setColorAt(0, kTop);
    g.setColorAt(1, kBottom);
  }
  p.fillRect(QRectF{QPointF{0, 0}, s}, g);
}

void Triangle(QPainter& p, const QRectF& r, bool up) {
  const double w = std::min(r.width(), r.height()) * 0.45;
  const QPointF c = r.center();
  const double d = up ? -1 : 1;
  QPolygonF t;
  t << QPointF{c.x() - w / 2, c.y() - d * w / 4}
    << QPointF{c.x() + w / 2, c.y() - d * w / 4}
    << QPointF{c.x(), c.y() + d * w / 4};
  p.setPen(Qt::NoPen);
  p.setBrush(kText);
  p.drawPolygon(t);
}

void DrawButton(QPainter& p, QSizeF s, const Button& b) {
  const double radius = std::min(b.rect.height(), b.rect.width()) * 0.25;
  p.setPen(Qt::NoPen);
  p.setBrush(b.primary ? kAccent : kPanel);
  p.drawRoundedRect(b.rect, radius, radius);
  switch (b.action) {
    case Action::kHourUp:
    case Action::kMinuteUp:
      Triangle(p, b.rect, true);
      return;
    case Action::kHourDown:
    case Action::kMinuteDown:
      Triangle(p, b.rect, false);
      return;
    case Action::kCityPrev:
    case Action::kCityNext: {
      // A chevron, drawn: no font needed.
      const QRectF r = b.rect;
      const double w = r.height() * 0.18;
      const double d = b.action == Action::kCityPrev ? -1 : 1;
      QPen pen{kText, std::max(2.0, r.height() * 0.07)};
      pen.setCapStyle(Qt::RoundCap);
      pen.setJoinStyle(Qt::RoundJoin);
      p.setPen(pen);
      p.setBrush(Qt::NoBrush);
      const QPointF c = r.center();
      p.drawPolyline(QPolygonF{} << QPointF{c.x() - d * w / 2, c.y() - w}
                                 << QPointF{c.x() + d * w / 2, c.y()}
                                 << QPointF{c.x() - d * w / 2, c.y() + w});
      return;
    }
    default:
      break;
  }
  p.setPen(b.primary ? kTop : kText);
  // Keys: as big as the key allows; names (networks) fit by eliding.
  const double size = b.action == Action::kKey
                          ? std::min(0.075, b.rect.height() * 0.55 / Unit(s))
                          : 0.075;
  p.setFont(Font(s, size, b.action != Action::kWifiPick));
  const double pad = b.rect.height() * 0.2;
  QRectF text = b.rect.adjusted(pad, 0, -pad, 0);
  if (b.action == Action::kWifiPick) {
    // Four bars, the strength's filled; the name after them.
    const double bh = b.rect.height() * 0.5;
    const double bw = bh * 0.22;
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 4; ++i) {
      const double h = bh * (i + 1) / 4;
      QColor c = b.primary ? kTop : kText;
      if (i >= b.bars) c.setAlphaF(0.25);
      p.setBrush(c);
      p.drawRect(QRectF{
          text.left() + i * bw * 1.6, b.rect.center().y() + bh / 2 - h, bw, h});
    }
    text.setLeft(text.left() + 4 * bw * 1.6 + pad);
    p.setPen(b.primary ? kTop : kText);
  }
  p.drawText(
      text,
      (b.action == Action::kWifiPick ? Qt::AlignLeft : Qt::AlignHCenter) |
          Qt::AlignVCenter,
      p.fontMetrics().elidedText(
          b.label, Qt::ElideRight, static_cast<int>(text.width())));
}

/// A bell, for the alarm indicator.
void Bell(QPainter& p, const QRectF& r, const QColor& c) {
  QPainterPath path;
  const double w = r.width();
  const double h = r.height();
  path.moveTo(r.left() + w * 0.15, r.top() + h * 0.78);
  path.cubicTo(r.left() + w * 0.28,
               r.top() + h * 0.6,
               r.left() + w * 0.18,
               r.top() + h * 0.12,
               r.center().x(),
               r.top() + h * 0.12);
  path.cubicTo(r.right() - w * 0.18,
               r.top() + h * 0.12,
               r.right() - w * 0.28,
               r.top() + h * 0.6,
               r.right() - w * 0.15,
               r.top() + h * 0.78);
  path.closeSubpath();
  p.setPen(Qt::NoPen);
  p.setBrush(c);
  p.drawPath(path);
  p.drawEllipse(QPointF{r.center().x(), r.top() + h * 0.88}, w * 0.1, w * 0.1);
}

QPainterPath CloudPath(const QRectF& r) {
  QPainterPath cloud;
  cloud.addRoundedRect(
      QRectF{
          r.left(), r.top() + r.height() * 0.45, r.width(), r.height() * 0.55},
      r.height() * 0.27,
      r.height() * 0.27);
  QPainterPath bump1;
  bump1.addEllipse(QRectF{r.left() + r.width() * 0.12,
                          r.top() + r.height() * 0.2,
                          r.width() * 0.42,
                          r.height() * 0.6});
  QPainterPath bump2;
  bump2.addEllipse(QRectF{r.left() + r.width() * 0.36,
                          r.top(),
                          r.width() * 0.5,
                          r.height() * 0.72});
  return cloud.united(bump1).united(bump2);
}

void Sun(QPainter& p, QPointF c, double radius) {
  QPen ray{kSun, std::max(1.5, radius * 0.16)};
  ray.setCapStyle(Qt::RoundCap);
  p.setPen(ray);
  for (int i = 0; i < 8; ++i) {
    const double a = i * std::numbers::pi / 4;
    p.drawLine(QPointF{c.x() + std::cos(a) * radius * 1.35,
                       c.y() + std::sin(a) * radius * 1.35},
               QPointF{c.x() + std::cos(a) * radius * 1.75,
                       c.y() + std::sin(a) * radius * 1.75});
  }
  p.setPen(Qt::NoPen);
  p.setBrush(kSun);
  p.drawEllipse(c, radius, radius);
}

void Moon(QPainter& p, QPointF c, double radius) {
  QPainterPath disc;
  disc.addEllipse(c, radius, radius);
  QPainterPath bite;
  bite.addEllipse(QPointF{c.x() + radius * 0.55, c.y() - radius * 0.3},
                  radius * 0.85,
                  radius * 0.85);
  p.setPen(Qt::NoPen);
  p.setBrush(kCloud);
  p.drawPath(disc.subtracted(bite));
}

void WeatherIcon(QPainter& p, const QRectF& r, Sky sky, bool day) {
  const QRectF cloud{r.left() + r.width() * 0.08,
                     r.top() + r.height() * 0.18,
                     r.width() * 0.84,
                     r.height() * 0.5};
  const auto celestial = [&](QPointF c, double radius) {
    day ? Sun(p, c, radius) : Moon(p, c, radius);
  };
  p.save();
  switch (sky) {
    case Sky::kClear:
      celestial(r.center(), r.width() * 0.24);
      break;
    case Sky::kPartlyCloudy:
      celestial({r.left() + r.width() * 0.36, r.top() + r.height() * 0.32},
                r.width() * 0.17);
      p.setBrush(kCloud);
      p.setPen(Qt::NoPen);
      p.drawPath(
          CloudPath(cloud.translated(r.width() * 0.06, r.height() * 0.12)));
      break;
    case Sky::kFog: {
      QPen pen{kCloud, std::max(2.0, r.height() * 0.07)};
      pen.setCapStyle(Qt::RoundCap);
      p.setPen(pen);
      for (int i = 0; i < 4; ++i) {
        const double y = r.top() + r.height() * (0.3 + i * 0.14);
        const double inset = (i % 2) ? r.width() * 0.2 : r.width() * 0.1;
        p.drawLine(QPointF{r.left() + inset, y}, QPointF{r.right() - inset, y});
      }
      break;
    }
    default: {
      p.setPen(Qt::NoPen);
      p.setBrush(kCloud);
      p.drawPath(CloudPath(cloud));
      const double below = cloud.bottom() + r.height() * 0.06;
      if (sky == Sky::kRain || sky == Sky::kDrizzle) {
        QPen pen{kRain, std::max(1.5, r.width() * 0.045)};
        pen.setCapStyle(Qt::RoundCap);
        p.setPen(pen);
        const int drops = sky == Sky::kRain ? 4 : 3;
        for (int i = 0; i < drops; ++i) {
          const double x =
              r.left() + r.width() * (0.25 + i * 0.5 / (drops - 1));
          p.drawLine(QPointF{x, below},
                     QPointF{x - r.width() * 0.05, below + r.height() * 0.18});
        }
      } else if (sky == Sky::kSnow) {
        p.setBrush(kText);
        for (int i = 0; i < 3; ++i) {
          const double x = r.left() + r.width() * (0.3 + i * 0.2);
          const double y = below + r.height() * ((i % 2) ? 0.15 : 0.06);
          p.drawEllipse(QPointF{x, y}, r.width() * 0.04, r.width() * 0.04);
        }
      } else if (sky == Sky::kThunder) {
        QPolygonF bolt;
        const double x = r.center().x();
        bolt << QPointF{x + r.width() * 0.06, below - r.height() * 0.04}
             << QPointF{x - r.width() * 0.08, below + r.height() * 0.14}
             << QPointF{x + r.width() * 0.01, below + r.height() * 0.14}
             << QPointF{x - r.width() * 0.05, below + r.height() * 0.3}
             << QPointF{x + r.width() * 0.12, below + r.height() * 0.08}
             << QPointF{x + r.width() * 0.03, below + r.height() * 0.08};
        p.setBrush(kSun);
        p.drawPolygon(bolt);
      }
      break;
    }
  }
  p.restore();
}

// ---------------------------------------------------------------------------
// Screens
// ---------------------------------------------------------------------------

void PaintClock(QPainter& p, QSizeF s, const View& v) {
  const double m = Margin(s);
  const QDateTime now = Local(v.local_s);
  const QLocale english{QLocale::English, QLocale::UnitedKingdom};

  // Top bar: the city left, the alarm right.
  const QRectF bar{m, m, s.width() - 2 * m, s.height() * 0.1};
  p.setFont(Font(s, 0.06));
  p.setPen(kDim);
  p.drawText(bar,
             Qt::AlignLeft | Qt::AlignVCenter,
             QString::fromLatin1(Cities()[v.settings.city].name));
  if (v.settings.alarm_enabled) {
    QString text = FormatTime(
        v.settings.alarm_hour, v.settings.alarm_minute, v.settings.use_24h);
    if (v.snoozed_until) {
      const QDateTime until = Local(*v.snoozed_until);
      text = QStringLiteral("Snooze to %1")
                 .arg(FormatTime(until.time().hour(),
                                 until.time().minute(),
                                 v.settings.use_24h));
    }
    const QFontMetricsF fm{p.font()};
    const double tw = fm.horizontalAdvance(text);
    p.setPen(kAccent);
    p.drawText(bar, Qt::AlignRight | Qt::AlignVCenter, text);
    const double bs = bar.height() * 0.7;
    Bell(p,
         QRectF{bar.right() - tw - bs * 1.3, bar.center().y() - bs / 2, bs, bs},
         kAccent);
  }

  // Time and date on the left 60 %, the weather on the right.
  const double top = bar.bottom() + m * 0.5;
  const double bottom = s.height() - m - s.height() * 0.17 - m;
  const QRectF left{m, top, (s.width() - 2 * m) * 0.6, bottom - top};
  const QRectF right{
      left.right() + m, top, s.width() - left.right() - 2 * m, bottom - top};

  const int hour = now.time().hour();
  QString time = FormatTime(hour, now.time().minute(), true);
  QString suffix;
  if (!v.settings.use_24h) {
    time = FormatTime(hour, now.time().minute(), false);
    suffix = time.right(2);
    time.chop(3);
  }
  QFont big = Font(s, 0.34, true);
  // Fit the time into the left column (narrow screens).
  for (int i = 0; i < 20; ++i) {
    if (QFontMetricsF{big}.horizontalAdvance(time) <= left.width() * 0.92)
      break;
    big.setPixelSize(std::max(8, static_cast<int>(big.pixelSize() * 0.92)));
  }
  const QFontMetricsF bfm{big};
  const QRectF timeRect{
      left.left(), left.top(), left.width(), left.height() * 0.72};
  p.setFont(big);
  p.setPen(kText);
  p.drawText(timeRect, Qt::AlignLeft | Qt::AlignVCenter, time);

  // Seconds (and AM/PM) small after the time.
  const double tw = bfm.horizontalAdvance(time);
  QFont small = Font(s, 0.08, true);
  p.setFont(small);
  p.setPen(kAccent);
  const QString sec =
      QStringLiteral("%1").arg(now.time().second(), 2, 10, QLatin1Char('0'));
  const double baseline =
      timeRect.center().y() + (bfm.ascent() - bfm.descent()) / 2;
  p.drawText(QPointF{left.left() + tw + m * 0.4, baseline}, sec);
  if (!suffix.isEmpty()) {
    p.setPen(kDim);
    p.drawText(
        QPointF{left.left() + tw + m * 0.4, baseline - bfm.ascent() * 0.55},
        suffix);
  }

  p.setFont(Font(s, 0.07));
  p.setPen(kDim);
  p.drawText(QRectF{left.left(),
                    timeRect.bottom(),
                    left.width(),
                    left.height() - timeRect.height()},
             Qt::AlignLeft | Qt::AlignTop,
             english.toString(now.date(), QStringLiteral("dddd, d MMMM")));

  // Weather panel.
  p.setPen(Qt::NoPen);
  p.setBrush(kPanel);
  const double radius = right.width() * 0.08;
  p.drawRoundedRect(right, radius, radius);
  const QRectF inner = right.adjusted(m * 0.6, m * 0.4, -m * 0.6, -m * 0.4);
  if (!v.weather) {
    WeatherIcon(
        p,
        QRectF{inner.left(), inner.top(), inner.width(), inner.height() * 0.5},
        Sky::kCloudy,
        true);
    p.setPen(kDim);
    p.setFont(Font(s, 0.05));
    p.drawText(QRectF{inner.left(),
                      inner.top() + inner.height() * 0.5,
                      inner.width(),
                      inner.height() * 0.5},
               Qt::AlignCenter | Qt::TextWordWrap,
               v.weather_status.isEmpty() ? QStringLiteral("No weather yet")
                                          : v.weather_status);
    return;
  }
  const Weather& w = *v.weather;
  const double iconSide = std::min(inner.width() * 0.6, inner.height() * 0.42);
  WeatherIcon(
      p,
      QRectF{
          inner.center().x() - iconSide / 2, inner.top(), iconSide, iconSide},
      SkyFromCode(w.code),
      w.is_day);
  double y = inner.top() + iconSide;
  p.setPen(kText);
  p.setFont(Font(s, 0.15, true));
  const double th = inner.height() * 0.26;
  p.drawText(QRectF{inner.left(), y, inner.width(), th},
             Qt::AlignCenter,
             Degrees(w.temperature_c));
  y += th;
  p.setFont(Font(s, 0.05));
  p.setPen(kText);
  const double lh = (inner.bottom() - y) / 2;
  p.drawText(QRectF{inner.left(), y, inner.width(), lh},
             Qt::AlignCenter,
             Describe(w.code));
  p.setPen(kDim);
  p.drawText(
      QRectF{inner.left(), y + lh, inner.width(), lh},
      Qt::AlignCenter,
      QStringLiteral("H %1  L %2").arg(Degrees(w.high_c), Degrees(w.low_c)));
}

void Title(QPainter& p, QSizeF s, const QString& text) {
  const double m = Margin(s);
  p.setPen(kText);
  p.setFont(Font(s, 0.09, true));
  p.drawText(QRectF{m, m, s.width() * 0.6, s.height() * 0.15},
             Qt::AlignLeft | Qt::AlignVCenter,
             text);
}

void PaintAlarm(QPainter& p, QSizeF s, const View& v) {
  Title(p, s, QStringLiteral("Alarm"));
  const int values[2] = {v.settings.alarm_hour, v.settings.alarm_minute};
  for (int c = 0; c < 2; ++c) {
    const QRectF col = AlarmDigits(s, c);
    const double bh = col.height() * 0.28;
    const QRectF digits{
        col.left(), col.top() + bh, col.width(), col.height() - 2 * bh};
    QString text = QStringLiteral("%1").arg(values[c], 2, 10, QLatin1Char('0'));
    if (c == 0 && !v.settings.use_24h) {
      text = QString::number(values[0] % 12 == 0 ? 12 : values[0] % 12);
    }
    QFont f = Font(s, 0.24, true);
    f.setPixelSize(std::max(8,
                            static_cast<int>(std::min<double>(
                                f.pixelSize(), digits.height() * 0.95))));
    p.setFont(f);
    p.setPen(v.settings.alarm_enabled ? kText : kDim);
    p.drawText(digits, Qt::AlignCenter, text);
  }
  // The colon between the columns, AM/PM after the minutes.
  const QRectF h = AlarmDigits(s, 0);
  const QRectF mi = AlarmDigits(s, 1);
  const double bh = h.height() * 0.28;
  const QRectF mid{
      h.right(), h.top() + bh, mi.left() - h.right(), h.height() - 2 * bh};
  p.setPen(kDim);
  p.setFont(Font(s, 0.2, true));
  p.drawText(mid, Qt::AlignCenter, QStringLiteral(":"));
  if (!v.settings.use_24h) {
    p.setFont(Font(s, 0.06, true));
    p.drawText(QRectF{mi.right(),
                      mi.top() + bh,
                      s.width() - mi.right(),
                      mi.height() - 2 * bh},
               Qt::AlignCenter,
               v.settings.alarm_hour < 12 ? QStringLiteral("AM")
                                          : QStringLiteral("PM"));
  }
}

void PaintSettings(QPainter& p, QSizeF s, const View& v) {
  Title(p, s, QStringLiteral("Settings"));
  const QRectF city = SettingsRow(s, 0);
  const QRectF fmt = SettingsRow(s, 1);
  const double label = city.width() * 0.3;
  p.setFont(Font(s, 0.065));
  p.setPen(kDim);
  p.drawText(QRectF{city.left(), city.top(), label, city.height()},
             Qt::AlignLeft | Qt::AlignVCenter,
             QStringLiteral("City"));
  p.drawText(QRectF{fmt.left(), fmt.top(), label, fmt.height()},
             Qt::AlignLeft | Qt::AlignVCenter,
             QStringLiteral("Clock"));
  const QRectF light = SettingsRow(s, 2);
  const QRectF night = SettingsRow(s, 3);
  p.drawText(QRectF{light.left(), light.top(), label, light.height()},
             Qt::AlignLeft | Qt::AlignVCenter,
             QStringLiteral("Brightness"));
  p.drawText(QRectF{night.left(), night.top(), label, night.height()},
             Qt::AlignLeft | Qt::AlignVCenter,
             QStringLiteral("Night"));
  const QRectF net = SettingsRow(s, 4);
  p.drawText(QRectF{net.left(), net.top(), label, net.height()},
             Qt::AlignLeft | Qt::AlignVCenter,
             QStringLiteral("Internet"));
  const QRectF fleet = SettingsRow(s, 5);
  p.drawText(QRectF{fleet.left(), fleet.top(), label, fleet.height()},
             Qt::AlignLeft | Qt::AlignVCenter,
             QStringLiteral("Fleet"));
  const double arrow = city.height() * 1.2;
  p.setPen(kText);
  p.setFont(Font(s, 0.07, true));
  p.drawText(QRectF{city.left() + label + arrow,
                    city.top(),
                    city.width() - label - 2 * arrow,
                    city.height()},
             Qt::AlignCenter,
             QString::fromLatin1(Cities()[v.settings.city].name));
  const double step = light.height() * 1.2;
  p.drawText(QRectF{light.left() + label + step,
                    light.top(),
                    light.width() - label - 2 * step,
                    light.height()},
             Qt::AlignCenter,
             QStringLiteral("%1 %").arg(v.settings.brightness));

  const double m = Margin(s);
  const QRectF last = SettingsRow(s, kSettingsRows - 1);
  p.setPen(kDim);
  p.setFont(Font(s, 0.045));
  QString zone = v.weather && !v.weather->timezone.isEmpty()
                     ? v.weather->timezone
                     : QStringLiteral("time zone from the weather service");
  p.drawText(
      QRectF{m, last.bottom(), s.width() - 2 * m, s.height() - last.bottom()},
      Qt::AlignLeft | Qt::AlignVCenter,
      QStringLiteral("%1 · weather by Open-Meteo.com").arg(zone));
}

void PaintWifi(QPainter& p, QSizeF s, const View& v) {
  Title(p, s, QStringLiteral("Wi-Fi"));
  const double m = Margin(s);
  const double h = s.height() * 0.15;
  p.setPen(kDim);
  p.setFont(Font(s, 0.05));
  QString status = v.wifi_status;
  if (status.isEmpty() && v.wifi_networks.empty()) {
    status = QStringLiteral("No networks found");
  }
  p.drawText(QRectF{m, s.height() - m - h, s.width() * 0.6, h},
             Qt::AlignLeft | Qt::AlignVCenter,
             p.fontMetrics().elidedText(
                 status, Qt::ElideRight, static_cast<int>(s.width() * 0.6)));
}

// Bluetooth: the list and a status line, or the passkey to compare.
void PaintBluetooth(QPainter& p, QSizeF s, const View& v) {
  const double m = Margin(s);
  const double w = s.width() - 2 * m;
  if (v.bt.passkey) {
    Title(p, s, QStringLiteral("Pair"));
    const double top = m + s.height() * 0.15 + m;
    p.setPen(kAccent);
    p.setFont(Font(s, 0.22, true));
    p.drawText(QRectF{m, top, w, s.height() * 0.3},
               Qt::AlignCenter,
               PasskeyText(*v.bt.passkey));
    p.setPen(kText);
    p.setFont(Font(s, 0.055));
    const QString ask = QStringLiteral("Does %1 show the same number?")
                            .arg(v.bt.passkey_device);
    p.drawText(
        QRectF{m, top + s.height() * 0.32, w, s.height() * 0.1},
        Qt::AlignCenter,
        p.fontMetrics().elidedText(ask, Qt::ElideMiddle, static_cast<int>(w)));
    return;
  }
  Title(p, s, QStringLiteral("Phone"));
  p.setFont(Font(s, 0.05));
  p.setPen(kDim);
  if (!v.bt.available) {
    p.drawText(QRectF{m, 0, w, s.height()},
               Qt::AlignCenter,
               QStringLiteral("Bluetooth is not available"));
    return;
  }
  if (v.bt.devices.empty()) {
    const QRectF r = BtRow(s, 0).united(BtRow(s, kBtRows - 1));
    p.drawText(r,
               Qt::AlignCenter | Qt::TextWordWrap,
               QStringLiteral("Open Bluetooth on the phone and switch on "
                              "Bluetooth tethering (sharing its internet)"));
  }
  const double h = s.height() * 0.15;
  QString status = v.bt.status;
  if (status.isEmpty()) {
    status = v.bt.scanning ? QStringLiteral("Scanning")
                           : QStringLiteral("Tap a phone to use its internet");
  }
  p.drawText(QRectF{m, s.height() - m - h, s.width() * 0.6, h},
             Qt::AlignLeft | Qt::AlignVCenter,
             p.fontMetrics().elidedText(
                 status, Qt::ElideRight, static_cast<int>(s.width() * 0.6)));
}

// The fleet: the claim code large, how to claim, what the fleet said.
void PaintFleet(QPainter& p, QSizeF s, const View& v) {
  Title(p, s, QStringLiteral("Fleet"));
  const double m = Margin(s);
  const double top = m + s.height() * 0.15 + m;
  const FleetStatus& f = v.fleet;
  QString big, line1, line2;
  if (!f.available) {
    big = QStringLiteral("—");
    line1 = QStringLiteral("No fleet service on this clock");
  } else if (f.claimed == true) {
    big = QStringLiteral("Claimed");
    line1 = QStringLiteral("Device %1").arg(f.device_id);
    line2 = f.server;
  } else {
    big = f.claim_code.isEmpty() ? QStringLiteral("…") : f.claim_code;
    line1 = QStringLiteral("Claim this clock: aember-fleet claim %1")
                .arg(f.claim_code);
    line2 = f.claimed == false
                ? QStringLiteral("Waiting at %1").arg(f.server)
                : QStringLiteral("Connecting to %1").arg(f.server);
  }
  const double w = s.width() - 2 * m;
  p.setPen(f.claimed == true ? kText : kAccent);
  p.setFont(Font(s, 0.2, true));
  p.drawText(QRectF{m, top, w, s.height() * 0.3}, Qt::AlignCenter, big);
  p.setPen(kText);
  p.setFont(Font(s, 0.055));
  const double y = top + s.height() * 0.33;
  const double h = s.height() * 0.1;
  p.drawText(
      QRectF{m, y, w, h},
      Qt::AlignCenter,
      p.fontMetrics().elidedText(line1, Qt::ElideRight, static_cast<int>(w)));
  p.setPen(kDim);
  p.drawText(
      QRectF{m, y + h, w, h},
      Qt::AlignCenter,
      p.fontMetrics().elidedText(line2, Qt::ElideMiddle, static_cast<int>(w)));
  p.drawText(QRectF{m, y + 2 * h, w, h},
             Qt::AlignCenter,
             QStringLiteral("aember-clock %1").arg(ClockVersion()));
}

void PaintKeyboard(QPainter& p, QSizeF s, const View& v) {
  const QString ssid =
      v.wifi_selected >= 0 &&
              v.wifi_selected < static_cast<int>(v.wifi_networks.size())
          ? v.wifi_networks[static_cast<size_t>(v.wifi_selected)].ssid
          : QString{};
  p.setFont(Font(s, 0.09, true));
  Title(p,
        s,
        p.fontMetrics().elidedText(
            ssid, Qt::ElideRight, static_cast<int>(s.width() * 0.55)));
  const QRectF field = PasswordField(s);
  p.setPen(Qt::NoPen);
  p.setBrush(kPanel);
  p.drawRoundedRect(field, field.height() * 0.2, field.height() * 0.2);
  p.setFont(Font(s, 0.065));
  p.setPen(v.password.isEmpty() ? kDim : kText);
  const QString text = v.password.isEmpty() ? (v.wifi_status.isEmpty()
                                                   ? QStringLiteral("Password")
                                                   : v.wifi_status)
                                            : v.password + QStringLiteral("_");
  const double pad = field.height() * 0.3;
  p.drawText(
      field.adjusted(pad, 0, -pad, 0),
      Qt::AlignLeft | Qt::AlignVCenter,
      p.fontMetrics().elidedText(
          text, Qt::ElideLeft, static_cast<int>(field.width() - 2 * pad)));
}

void PaintRinging(QPainter& p, QSizeF s, const View& v) {
  const double m = Margin(s);
  const QDateTime now = Local(v.local_s);
  const QRectF area{
      m, m, s.width() - 2 * m, s.height() - 3 * m - s.height() * 0.24};
  const double bs = area.height() * 0.28;
  Bell(p, QRectF{area.center().x() - bs / 2, area.top(), bs, bs}, kText);
  p.setPen(kText);
  p.setFont(Font(s, 0.26, true));
  p.drawText(
      QRectF{area.left(), area.top() + bs, area.width(), area.height() - bs},
      Qt::AlignCenter,
      FormatTime(now.time().hour(), now.time().minute(), v.settings.use_24h));
}

}  // namespace

std::vector<Button> Buttons(const View& v, QSizeF s) {
  if (v.ringing) return RingingButtons(v, s);
  switch (v.screen) {
    case Screen::kClock:
      return ClockButtons(s);
    case Screen::kAlarm:
      return AlarmButtons(v, s);
    case Screen::kSettings:
      return SettingsButtons(v, s);
    case Screen::kWifi:
      return WifiButtons(v, s);
    case Screen::kWifiPassword:
      return KeyboardButtons(v, s);
    case Screen::kFleet:
      return FleetButtons(s);
    case Screen::kBluetooth:
      return BtButtons(v, s);
  }
  return {};
}

Action HitTest(const View& v, QSizeF s, QPointF pos) {
  const auto b = HitButton(v, s, pos);
  return b ? b->action : Action::kNone;
}

std::optional<Button> HitButton(const View& v, QSizeF s, QPointF pos) {
  for (const Button& b : Buttons(v, s)) {
    if (b.rect.contains(pos)) return b;
  }
  return std::nullopt;
}

QString FormatTime(int hour, int minute, bool use_24h) {
  const QString mm = QStringLiteral("%1").arg(minute, 2, 10, QLatin1Char('0'));
  if (use_24h) {
    return QStringLiteral("%1:%2").arg(hour, 2, 10, QLatin1Char('0')).arg(mm);
  }
  const int h12 = hour % 12 == 0 ? 12 : hour % 12;
  return QStringLiteral("%1:%2 %3")
      .arg(h12)
      .arg(mm, hour < 12 ? QStringLiteral("AM") : QStringLiteral("PM"));
}

void Paint(QPainter& p, QSize size, const View& v) {
  const QSizeF s{size};
  p.setRenderHint(QPainter::Antialiasing);
  p.setRenderHint(QPainter::TextAntialiasing);
  Background(p, s, v.ringing, v.local_s % 2 == 0);
  if (v.ringing) {
    PaintRinging(p, s, v);
  } else {
    switch (v.screen) {
      case Screen::kClock:
        PaintClock(p, s, v);
        break;
      case Screen::kAlarm:
        PaintAlarm(p, s, v);
        break;
      case Screen::kSettings:
        PaintSettings(p, s, v);
        break;
      case Screen::kWifi:
        PaintWifi(p, s, v);
        break;
      case Screen::kWifiPassword:
        PaintKeyboard(p, s, v);
        break;
      case Screen::kFleet:
        PaintFleet(p, s, v);
        break;
      case Screen::kBluetooth:
        PaintBluetooth(p, s, v);
        break;
    }
  }
  for (const Button& b : Buttons(v, s)) DrawButton(p, s, b);
}

}  // namespace aember::clock
