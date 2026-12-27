#include <QColor>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <cstdlib>
#include <cstring>
#include <set>
#include <thread>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "fake-bluez.h"
#include <aember-clock/alarm-sound.h>
#include <aember-clock/alarm.h>
#include <aember-clock/backlight.h>
#include <aember-clock/bluetooth.h>
#include <aember-clock/clock-model.h>
#include <aember-clock/clock-window.h>
#include <aember-clock/platform.h>
#include <aember-clock/settings.h>
#include <aember-clock/ui.h>
#include <aember-clock/weather.h>
#include <aember-clock/wifi.h>

using namespace aember::clock;

namespace {

// What wpa_supplicant prints for SCAN_RESULTS (tabs between the fields).
const QString kScan = QStringLiteral(
    "bssid / frequency / signal level / flags / ssid\n"
    "aa:aa:aa:aa:aa:01\t2412\t-71\t[WPA2-PSK-CCMP][ESS]\tHome\n"
    "aa:aa:aa:aa:aa:02\t5180\t-48\t[WPA2-PSK-CCMP][ESS]\tHome\n"
    "aa:aa:aa:aa:aa:03\t2437\t-60\t[ESS]\tCafe Free\n"
    "aa:aa:aa:aa:aa:04\t2462\t-80\t[WPA2-PSK-CCMP][ESS]\t\n"
    "aa:aa:aa:aa:aa:05\t2412\t-66\t[SAE][ESS]\tM\\xc3\\xbcller WLAN\n"
    "aa:aa:aa:aa:aa:06\t2412\t-90\t[WPA2-PSK-CCMP][ESS]\tNeighbour with a very "
    "long network name\n");

BtDevice Phone(const char* name, bool paired = false, bool online = false) {
  BtDevice d;
  d.path = QStringLiteral("/org/bluez/hci0/dev_%1").arg(QLatin1String(name));
  d.address = QStringLiteral("11:22:33:44:55:66");
  d.name = QLatin1String(name);
  d.named = true;
  d.paired = paired;
  d.online = online;
  d.phone = d.nap = true;
  return d;
}

View WifiView() {
  View v;
  v.bt.available = true;
  v.bt.devices = {Phone("Pixel 8", true, true),
                  Phone("Galaxy"),
                  Phone("iPhone"),
                  Phone("Moto"),
                  Phone("Nokia")};
  v.bt.network = QStringLiteral("11:22:33:44:55:66");
  v.bt.network_name = QStringLiteral("Pixel 8");
  v.wifi_networks = ParseScanResults(kScan);
  v.wifi_connected = QStringLiteral("Home");
  v.wifi_selected = 0;
  v.password = QStringLiteral("secret");
  return v;
}

}  // namespace

namespace {

// A real Open-Meteo answer (Nuremberg, 2026-12-26).
const QByteArray kWeather =
    R"({"latitude":49.446003,"longitude":11.093211,"utc_offset_seconds":3600,)"
    R"("timezone":"Europe/Berlin","timezone_abbreviation":"GMT+1",)"
    R"("current":{"time":"2026-12-26T11:15","interval":900,)"
    R"("temperature_2m":8.1,"weather_code":3,"is_day":1},)"
    R"("daily":{"time":["2026-12-26"],"temperature_2m_max":[9.3],)"
    R"("temperature_2m_min":[6.6]}})";

/// 2026-12-26 06:59:00 UTC.
constexpr qint64 kMorningUtc = 1798268340;

Settings AlarmAt(int hour, int minute) {
  Settings s;
  s.alarm_enabled = true;
  s.alarm_hour = hour;
  s.alarm_minute = minute;
  return s;
}

/// Local seconds for @p hour:@p minute:@p second on 2026-12-26.
qint64 LocalAt(int hour, int minute, int second = 0) {
  return 1798243200 + hour * 3600 + minute * 60 + second;  // 00:00 that day
}

const QList<QSize> kSizes{{320, 240}, {480, 320}, {800, 480}, {1920, 1080}};

QPointF CenterOf(const View& v, QSizeF size, Action a) {
  for (const Button& b : Buttons(v, size)) {
    if (b.action == a) return b.rect.center();
  }
  return {-1, -1};
}

}  // namespace

class ClockTest : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase() { qputenv("QT_QPA_FONTDIR", AEMBER_CLOCK_FONT_DIR); }

  // ----- weather -----------------------------------------------------------

  void ParsesOpenMeteo() {
    const auto w = ParseWeather(kWeather);
    QVERIFY(w.has_value());
    QCOMPARE(w->temperature_c, 8.1);
    QCOMPARE(w->code, 3);
    QCOMPARE(w->high_c, 9.3);
    QCOMPARE(w->low_c, 6.6);
    QCOMPARE(w->utc_offset_s, 3600);
    QCOMPARE(w->timezone, QStringLiteral("Europe/Berlin"));
    QVERIFY(w->is_day);
  }

  void RejectsBadWeather() {
    QVERIFY(!ParseWeather("").has_value());
    QVERIFY(!ParseWeather("[]").has_value());
    QVERIFY(!ParseWeather("{\"current\":{}}").has_value());
    QVERIFY(!ParseWeather("{\"current\":{\"temperature_2m\":\"8\","
                          "\"weather_code\":3}}")
                 .has_value());
  }

  void WeatherDefaultsAndLimits() {
    // No daily, no offset: high/low = current, UTC.
    const auto w = ParseWeather(
        R"({"current":{"temperature_2m":-3.4,"weather_code":71}})");
    QVERIFY(w.has_value());
    QCOMPARE(w->high_c, -3.4);
    QCOMPARE(w->low_c, -3.4);
    QCOMPARE(w->utc_offset_s, 0);
    const auto far = ParseWeather(
        R"({"utc_offset_seconds":999999,"current":{"temperature_2m":1,"weather_code":0}})");
    QCOMPARE(far->utc_offset_s, 0);
  }

  void WeatherUrlAsksForWhatIsParsed() {
    const QString url = WeatherUrl(49.4521, 11.0767).toString();
    QVERIFY(url.startsWith(
        QStringLiteral("http://api.open-meteo.com/v1/forecast?")));
    QVERIFY(url.contains(QStringLiteral("latitude=49.4521")));
    QVERIFY(url.contains(QStringLiteral("temperature_2m,weather_code,is_day")));
    QVERIFY(url.contains(QStringLiteral("timezone=auto")));
    QVERIFY(WeatherUrl(1, 2, true)
                .toString()
                .startsWith(
                    QStringLiteral("https://api.open-meteo.com/v1/forecast?")));
  }

  void SkyCodes() {
    QCOMPARE(SkyFromCode(0), Sky::kClear);
    QCOMPARE(SkyFromCode(2), Sky::kPartlyCloudy);
    QCOMPARE(SkyFromCode(45), Sky::kFog);
    QCOMPARE(SkyFromCode(53), Sky::kDrizzle);
    QCOMPARE(SkyFromCode(81), Sky::kRain);
    QCOMPARE(SkyFromCode(75), Sky::kSnow);
    QCOMPARE(SkyFromCode(95), Sky::kThunder);
    QCOMPARE(SkyFromCode(12345), Sky::kCloudy);
    QCOMPARE(Describe(61), QStringLiteral("Light rain"));
    QCOMPARE(Describe(7), QStringLiteral("Weather 7"));
  }

  // ----- settings ----------------------------------------------------------

  void SettingsRoundTrip() {
    Settings s;
    s.city = 5;
    s.use_24h = false;
    s.alarm_enabled = true;
    s.alarm_hour = 6;
    s.alarm_minute = 45;
    s.snooze_minutes = 5;
    QCOMPARE(SettingsFromJson(ToJson(s)).value(), s);
  }

  void SettingsAreLenient() {
    QVERIFY(!SettingsFromJson("nope").has_value());
    const auto s = SettingsFromJson(
        R"({"city":"Atlantis","alarm_hour":99,"alarm_minute":"x","use_24h":1})");
    QVERIFY(s.has_value());
    QCOMPARE(s->city, 0);
    QCOMPARE(s->alarm_hour, 23);
    QCOMPARE(s->alarm_minute, 0);
    QCOMPARE(s->use_24h, true);
  }

  void SettingsFile() {
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("sub/settings.json"));
    QCOMPARE(LoadSettings(path), Settings{});  // missing: defaults
    Settings s = AlarmAt(6, 30);
    QVERIFY(SaveSettings(path, s));
    QCOMPARE(LoadSettings(path), s);
    QFile broken{path};
    QVERIFY(broken.open(QIODevice::WriteOnly | QIODevice::Truncate));
    broken.write("{");
    broken.close();
    QCOMPARE(LoadSettings(path), Settings{});
  }

  void CityNamesAreUnique() {
    std::set<QString> names;
    for (const City& c : Cities()) names.insert(QString::fromLatin1(c.name));
    QCOMPARE(names.size(), Cities().size());
  }

  // ----- alarm -------------------------------------------------------------

  void AlarmRingsOnceAtItsMinute() {
    Alarm a;
    const Settings s = AlarmAt(7, 0);
    QVERIFY(!a.Tick(s, LocalAt(6, 59, 59)));
    QVERIFY(a.Tick(s, LocalAt(7, 0, 0)));
    QVERIFY(a.ringing());
    a.Stop();
    QVERIFY(!a.Tick(s, LocalAt(7, 0, 30)));  // same minute: not again
    QVERIFY(!a.ringing());
    QVERIFY(a.Tick(s, LocalAt(7, 0, 0) + 24 * 3600));  // the next day
  }

  void AlarmOffNeverRings() {
    Alarm a;
    Settings s = AlarmAt(7, 0);
    s.alarm_enabled = false;
    QVERIFY(!a.Tick(s, LocalAt(7, 0)));
    QVERIFY(!a.ringing());
  }

  void SnoozeRingsAgain() {
    Alarm a;
    Settings s = AlarmAt(7, 0);
    s.snooze_minutes = 9;
    QVERIFY(a.Tick(s, LocalAt(7, 0)));
    a.Snooze(s, LocalAt(7, 0, 10));
    QVERIFY(!a.ringing());
    QCOMPARE(a.snoozed_until().value(), LocalAt(7, 9, 10));
    QVERIFY(!a.Tick(s, LocalAt(7, 9, 9)));
    QVERIFY(a.Tick(s, LocalAt(7, 9, 10)));
    QVERIFY(!a.snoozed_until().has_value());
  }

  void TurningOffDropsTheSnooze() {
    Alarm a;
    Settings s = AlarmAt(7, 0);
    a.Tick(s, LocalAt(7, 0));
    a.Snooze(s, LocalAt(7, 0));
    s.alarm_enabled = false;
    QVERIFY(!a.Tick(s, LocalAt(7, 1)));
    QVERIFY(!a.snoozed_until().has_value());
    s.alarm_enabled = true;
    QVERIFY(!a.Tick(s, LocalAt(7, 9)));
  }

  void RingingStopsByItself() {
    Alarm a;
    const Settings s = AlarmAt(7, 0);
    a.Tick(s, LocalAt(7, 0));
    a.Tick(s, LocalAt(7, 19, 59));
    QVERIFY(a.ringing());
    a.Tick(s, LocalAt(7, 20, 0));
    QVERIFY(!a.ringing());
  }

  void MinuteOfDayBeforeEpoch() {
    QCOMPARE(MinuteOfDay(-60), 24 * 60 - 1);
    QCOMPARE(MinuteOfDay(0), 0);
    QCOMPARE(MinuteOf(-1), -1);
  }

  // ----- model: taps -------------------------------------------------------

  void TapsChangeTheAlarm() {
    ClockModel m;
    const QSizeF size{480, 320};
    m.Tick(kMorningUtc);
    auto tap = [&](Action a) {
      return m.Tap(CenterOf(m.view(), size, a), size, kMorningUtc);
    };
    QCOMPARE(tap(Action::kOpenAlarm).save_settings, false);
    QCOMPARE(m.view().screen, Screen::kAlarm);
    QVERIFY(tap(Action::kHourDown).save_settings);
    QCOMPARE(m.settings().alarm_hour, 6);
    tap(Action::kMinuteDown);
    QCOMPARE(m.settings().alarm_minute, 55);
    tap(Action::kMinuteUp);
    QCOMPARE(m.settings().alarm_minute, 0);
    tap(Action::kAlarmToggle);
    QVERIFY(m.settings().alarm_enabled);
    tap(Action::kBack);
    QCOMPARE(m.view().screen, Screen::kClock);
  }

  void HoursAndMinutesWrap() {
    ClockModel m;
    for (int i = 0; i < 24; ++i) m.Apply(Action::kHourUp, 0);
    QCOMPARE(m.settings().alarm_hour, 7);
    for (int i = 0; i < 12; ++i) m.Apply(Action::kMinuteUp, 0);
    QCOMPARE(m.settings().alarm_minute, 0);
    Settings s;
    s.alarm_minute = 7;  // from a file: off the 5-minute grid
    ClockModel odd{s};
    odd.Apply(Action::kMinuteUp, 0);
    QCOMPARE(odd.settings().alarm_minute, 10);
    ClockModel odd2{s};
    odd2.Apply(Action::kMinuteDown, 0);
    QCOMPARE(odd2.settings().alarm_minute, 5);
  }

  void CityChangeAsksForWeather() {
    ClockModel m;
    m.SetWeather(*ParseWeather(kWeather));
    const auto e = m.Apply(Action::kCityNext, 0);
    QVERIFY(e.fetch_weather);
    QVERIFY(e.save_settings);
    QCOMPARE(m.settings().city, 1);
    QVERIFY(!m.view().weather.has_value());
    m.Apply(Action::kCityPrev, 0);
    m.Apply(Action::kCityPrev, 0);
    QCOMPARE(m.settings().city, static_cast<int>(Cities().size()) - 1);
  }

  void LocalTimeFromWeatherThenCity() {
    Settings s;
    s.city = 8;  // New York, -5 h before the weather says otherwise
    ClockModel m{s};
    QCOMPARE(m.LocalSeconds(36000), 36000 - 5 * 3600);
    Weather w;
    w.utc_offset_s = -4 * 3600;
    m.SetWeather(w);
    QCOMPARE(m.LocalSeconds(36000), 36000 - 4 * 3600);
  }

  void IdleGoesBackToTheClock() {
    ClockModel m;
    m.Apply(Action::kOpenSettings, 1000);
    m.Tick(1000 + ClockModel::kIdleBackS - 1);
    QCOMPARE(m.view().screen, Screen::kSettings);
    m.Tick(1000 + ClockModel::kIdleBackS);
    QCOMPARE(m.view().screen, Screen::kClock);
  }

  void RingingOnlyListensToSnoozeAndStop() {
    // Nuremberg before the weather: UTC+1. Alarm 08:00 local = 07:00 UTC.
    ClockModel m{AlarmAt(8, 0)};
    QVERIFY(!m.Tick(kMorningUtc));
    QVERIFY(m.Tick(kMorningUtc + 60));
    const QSizeF size{800, 480};
    const auto buttons = Buttons(m.view(), size);
    QCOMPARE(buttons.size(), std::size_t{2});
    QCOMPARE(m.Tap({1, 1}, size, kMorningUtc + 61).repaint, false);
    QVERIFY(m.ringing());
    m.Tap(CenterOf(m.view(), size, Action::kSnooze), size, kMorningUtc + 62);
    QVERIFY(!m.ringing());
    QVERIFY(m.view().snoozed_until.has_value());
  }

  void EveryButtonIsInsideTheFrameAndApart() {
    for (const QSize& size : kSizes) {
      for (Screen screen : {Screen::kClock,
                            Screen::kAlarm,
                            Screen::kSettings,
                            Screen::kWifi,
                            Screen::kWifiPassword,
                            Screen::kFleet,
                            Screen::kBluetooth}) {
        for (bool ringing : {false, true}) {
          View v = WifiView();
          v.screen = screen;
          v.ringing = ringing;
          const auto b = Buttons(v, QSizeF{size});
          QVERIFY(!b.empty());
          const QRectF frame{QPointF{0, 0}, QSizeF{size}};
          for (std::size_t i = 0; i < b.size(); ++i) {
            QVERIFY2(frame.contains(b[i].rect), qPrintable(b[i].label));
            QVERIFY(b[i].rect.width() >= 20 && b[i].rect.height() >= 20);
            for (std::size_t j = i + 1; j < b.size(); ++j) {
              QVERIFY(!b[i].rect.intersects(b[j].rect));
            }
            QCOMPARE(HitTest(v, QSizeF{size}, b[i].rect.center()), b[i].action);
          }
        }
      }
    }
  }

  void FormatsTime() {
    QCOMPARE(FormatTime(7, 5, true), QStringLiteral("07:05"));
    QCOMPARE(FormatTime(0, 0, false), QStringLiteral("12:00 AM"));
    QCOMPARE(FormatTime(12, 30, false), QStringLiteral("12:30 PM"));
    QCOMPARE(FormatTime(23, 59, false), QStringLiteral("11:59 PM"));
  }

  // ----- drawing -----------------------------------------------------------

  void PaintsEveryScreenAtEverySize() {
    for (const QSize& size : kSizes) {
      for (Screen screen : {Screen::kClock,
                            Screen::kAlarm,
                            Screen::kSettings,
                            Screen::kWifi,
                            Screen::kWifiPassword,
                            Screen::kFleet,
                            Screen::kBluetooth}) {
        View v = WifiView();
        v.screen = screen;
        v.local_s = LocalAt(7, 42, 13);
        v.settings = AlarmAt(6, 30);
        v.weather = ParseWeather(kWeather);
        QImage image{size, QImage::Format_RGB32};
        image.fill(Qt::magenta);
        {
          QPainter p{&image};
          Paint(p, size, v);
        }
        // Painted everywhere (the background), not blank.
        QVERIFY(image.pixelColor(0, 0) != QColor{Qt::magenta});
        QVERIFY(image.pixelColor(size.width() - 1, size.height() - 1) !=
                QColor{Qt::magenta});
        std::set<QRgb> colors;
        for (int y = 0; y < size.height(); y += 3) {
          for (int x = 0; x < size.width(); x += 3)
            colors.insert(image.pixel(x, y));
        }
        QVERIFY(colors.size() > 20);
      }
    }
  }

  void PaintsEveryWeatherAndTheRingingScreen() {
    for (int code : {0, 2, 3, 45, 53, 63, 73, 95}) {
      for (bool day : {true, false}) {
        View v;
        Weather w;
        w.code = code;
        w.is_day = day;
        v.weather = w;
        v.settings.use_24h = false;
        QImage image{QSize{480, 320}, QImage::Format_RGB32};
        QPainter p{&image};
        Paint(p, image.size(), v);
      }
    }
    View ringing;
    ringing.ringing = true;
    ringing.local_s = 2;
    QImage a{QSize{480, 320}, QImage::Format_RGB32};
    QImage b{QSize{480, 320}, QImage::Format_RGB32};
    {
      QPainter p{&a};
      Paint(p, a.size(), ringing);
    }
    ringing.local_s = 3;
    {
      QPainter p{&b};
      Paint(p, b.size(), ringing);
    }
    QVERIFY(a != b);  // it flashes
  }

  // ----- input -------------------------------------------------------------

  void AbsolutePointersOnly() {
    QCOMPARE(AbsolutePointerParameters({}), QByteArray{});
    const std::vector<InputCaps> inputs{
        {QStringLiteral("/dev/input/event0"), false, false, false},  // keys
        {QStringLiteral("/dev/input/event1"),
         true,
         true,
         false},  // touchscreen
        {QStringLiteral("/dev/input/event2"), true, false, true},  // usb-tablet
        {QStringLiteral("/dev/input/event3"), false, false, true},  // mouse
    };
    QCOMPARE(AbsolutePointerParameters(inputs),
             QByteArray{"/dev/input/event2:abs"});
  }

  void ScanSkipsWhatIsNotADevice() {
    QTemporaryDir dir;
    QFile f{dir.filePath(QStringLiteral("event0"))};
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.close();
    QVERIFY(ScanInputs(dir.path()).empty());
    QVERIFY(ScanInputs(dir.filePath(QStringLiteral("missing"))).empty());
  }

  // ----- fleet ---------------------------------------------------------------

  void FleetStatusFromAuth() {
    auto f = ParseFleetStatus(
        R"({"ok":true,"enrolled":true,"claimed":false,"claim_code":"K7QF-29XM",)"
        R"("device_id":"d1","server":"https://fleet:8443"})"
        "\n");
    QVERIFY(f.available);
    QCOMPARE(f.claimed, std::optional<bool>{false});
    QCOMPARE(f.claim_code, QStringLiteral("K7QF-29XM"));
    QCOMPARE(FleetSummary(f), QStringLiteral("Code K7QF-29XM"));
    f = ParseFleetStatus(
        R"({"ok":true,"claimed":null,"claim_code":"K7QF-29XM"})");
    QVERIFY(!f.claimed.has_value());
    f = ParseFleetStatus(R"({"ok":true,"claimed":true})");
    QCOMPARE(FleetSummary(f), QStringLiteral("Claimed"));
    for (const char* bad : {"", "nonsense", "[]", R"({"ok":false})"}) {
      QVERIFY(!ParseFleetStatus(bad).available);
    }
    QCOMPARE(FleetSummary(FleetStatus{}), QStringLiteral("Not set up"));
    // No aember-auth: nobody answers, quickly.
    QVERIFY(
        QueryFleetStatus(QStringLiteral("/nonexistent/auth.sock")).isEmpty());
  }

  void FleetScreenFromSettingsAndBack() {
    ClockModel model;
    model.Apply(Action::kOpenSettings, 0);
    FleetStatus f;
    f.available = true;
    f.claimed = false;
    f.claim_code = QStringLiteral("K7QF-29XM");
    model.SetFleet(f);
    const QSizeF size{800, 480};
    bool found = false;
    for (const Button& b : Buttons(model.view(), size)) {
      if (b.action == Action::kOpenFleet) {
        found = true;
        QCOMPARE(b.label, QStringLiteral("Code K7QF-29XM"));
      }
    }
    QVERIFY(found);
    model.Apply(Action::kOpenFleet, 0);
    QCOMPARE(model.view().screen, Screen::kFleet);
    QImage img(size.toSize(), QImage::Format_ARGB32);
    QPainter p(&img);
    Paint(p, size.toSize(), model.view());  // draws without trouble
    p.end();
    model.Apply(Action::kBack, 0);
    QCOMPARE(model.view().screen, Screen::kSettings);
  }

  void FontDirNextToTheProgram() {
    // Regression: started through a dynamic loader (run.py dev),
    // /proc/self/exe is the loader, so the fonts were looked for next to it
    // and every text drew as boxes; an absolute argv[0] must win.
    QCOMPARE(FontDir("/b/stage/usr/bin/aember-clock",
                     "/sdk/lib/ld-linux-x86-64.so.2"),
             std::string{"/b/stage/usr/share/aember-clock/fonts"});
    QCOMPARE(FontDir("aember-clock", "/usr/bin/aember-clock"),
             std::string{"/usr/share/aember-clock/fonts"});
    QCOMPARE(FontDir(nullptr, ""),
             std::string{"/usr/share/aember-clock/fonts"});
  }

  void PlatformNeedsACharacterDevice() {
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("fb0"));
    QFile f{file};
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.close();
    QCOMPARE(ChoosePlatform(file), QByteArray{"offscreen"});
    QCOMPARE(ChoosePlatform(QStringLiteral("/dev/null")),
             QByteArray{"linuxfb"});
  }

  // ----- window ------------------------------------------------------------

  void WindowSavesSettingsAndUsesWeather() {
    QTemporaryDir dir;
    WindowOptions o;
    o.settings_path = dir.filePath(QStringLiteral("settings.json"));
    o.offline = true;
    o.now = [] { return kMorningUtc; };
    ClockWindow w{o};
    w.resize(480, 320);
    QCOMPARE(w.model().view().weather_status, QStringLiteral("Offline"));
    w.OnWeatherReply(kWeather, {});
    QVERIFY(w.model().view().weather.has_value());
    w.OnWeatherReply({}, QStringLiteral("Host not found"));
    QVERIFY(w.model().view().weather.has_value());  // kept
    QCOMPARE(w.Render(QSize{480, 320}).size(), QSize(480, 320));
  }

  void WindowWritesTheScreenshot() {
    QTemporaryDir dir;
    WindowOptions o;
    o.settings_path = dir.filePath(QStringLiteral("settings.json"));
    o.offline = true;
    o.screenshot = dir.filePath(QStringLiteral("shot.png"));
    o.now = [] { return kMorningUtc; };
    ClockWindow w{o};
    QImage shot{o.screenshot};
    QCOMPARE(shot.size(), QSize(800, 480));
  }

  void ScreenshotQuitEndsTheEventLoop() {
    // Regression: offline, the screenshot is taken in the constructor's
    // first tick, before exec(); exit() there was lost and --quit hung.
    QTemporaryDir dir;
    WindowOptions o;
    o.settings_path = dir.filePath(QStringLiteral("settings.json"));
    o.offline = true;
    o.screenshot = dir.filePath(QStringLiteral("shot.png"));
    o.quit_after_screenshot = true;
    o.now = [] { return kMorningUtc; };
    ClockWindow w{o};
    QTimer guard;
    guard.setSingleShot(true);
    QObject::connect(
        &guard, &QTimer::timeout, [] { QCoreApplication::exit(7); });
    guard.start(5000);
    QCOMPARE(QCoreApplication::exec(), 0);
  }

  void backlightDimsAtNightUntilTheAlarm() {
    Settings s;
    s.brightness = 80;
    s.alarm_enabled = true;
    s.alarm_hour = 6;
    s.alarm_minute = 30;
    QCOMPARE(BacklightPercent(s, 12 * 60, false, false), 80);
    QCOMPARE(BacklightPercent(s, 22 * 60, false, false), kNightPercent);
    QCOMPARE(BacklightPercent(s, 3 * 60, false, false), kNightPercent);
    QCOMPARE(BacklightPercent(s, 6 * 60 + 29, false, false), kNightPercent);
    QCOMPARE(BacklightPercent(s, 6 * 60 + 30, false, false), 80);
    // Ringing or just tapped: full setting; night_dim off: never dimmed.
    QCOMPARE(BacklightPercent(s, 3 * 60, true, false), 80);
    QCOMPARE(BacklightPercent(s, 3 * 60, false, true), 80);
    s.night_dim = false;
    QCOMPARE(BacklightPercent(s, 3 * 60, false, false), 80);
    // No alarm: the night ends at 07:00. An alarm after 22:00: only the
    // stretch in between is night.
    s.night_dim = true;
    s.alarm_enabled = false;
    QCOMPARE(BacklightPercent(s, 6 * 60 + 59, false, false), kNightPercent);
    QCOMPARE(BacklightPercent(s, 7 * 60, false, false), 80);
    s.alarm_enabled = true;
    s.alarm_hour = 23;
    s.alarm_minute = 0;
    QCOMPARE(BacklightPercent(s, 22 * 60 + 30, false, false), kNightPercent);
    QCOMPARE(BacklightPercent(s, 23 * 60 + 30, false, false), 80);
  }

  void backlightWritesTheLevelToSysfs() {
    QTemporaryDir tmp;
    QVERIFY(QDir{tmp.path()}.mkpath("backlight"));
    const QString dev = tmp.path() + "/backlight";
    QFile max{dev + "/max_brightness"};
    QVERIFY(max.open(QIODevice::WriteOnly));
    max.write("255\n");
    max.close();
    Backlight light{tmp.path()};
    QVERIFY(light.available());
    light.Set(50);
    QFile b{dev + "/brightness"};
    QVERIFY(b.open(QIODevice::ReadOnly));
    QCOMPARE(b.readAll(), QByteArray("128"));
    b.close();
    light.Set(0);  // never fully off: the screen stays readable
    QVERIFY(b.open(QIODevice::ReadOnly));
    QCOMPARE(b.readAll(), QByteArray("1"));
    QVERIFY(!Backlight{tmp.path() + "/none"}.available());
  }

  void brightnessSettingsRoundTripAndClamp() {
    Settings s;
    s.brightness = 40;
    s.night_dim = false;
    QCOMPARE(SettingsFromJson(ToJson(s)).value(), s);
    const auto odd = SettingsFromJson(R"({"brightness": 3})");
    QCOMPARE(odd->brightness, 10);
    QCOMPARE(SettingsFromJson(R"({"brightness": 1000})")->brightness, 100);
    QCOMPARE(SettingsFromJson(R"({"brightness": 44})")->brightness, 40);
    ClockModel model{s};
    model.Apply(Action::kBrightnessUp, 0);
    QCOMPARE(model.settings().brightness, 50);
    for (int i = 0; i < 20; ++i) model.Apply(Action::kBrightnessDown, 0);
    QCOMPARE(model.settings().brightness, 10);
    QVERIFY(model.Apply(Action::kNightDimToggle, 0).save_settings);
    QVERIFY(model.settings().night_dim);
  }

  void alarmSoundBeepsThenPausesAndGetsLouder() {
    const auto first = AlarmPcm(0, kPatternFrames);
    QCOMPARE(first.size(), std::size_t(kPatternFrames) * kSoundChannels);
    const auto peak = [&](const std::vector<std::int16_t>& pcm,
                          int from,
                          int to) {
      int m = 0;
      for (int i = from; i < to; ++i) {
        m = std::max(m, std::abs(int(pcm[std::size_t(i) * kSoundChannels])));
      }
      return m;
    };
    const int beep = kSoundRate * 150 / 1000;
    QVERIFY(peak(first, 0, beep) > 1000);              // a beep
    QCOMPARE(peak(first, beep + 10, beep + 4000), 0);  // the gap
    QCOMPARE(peak(first, kPatternFrames - 20000, kPatternFrames), 0);  // pause
    // Both channels the same; louder after the ramp; never clipping.
    QCOMPARE(first[100], first[101]);
    const auto later = AlarmPcm(std::int64_t(kRampS) * kSoundRate, beep);
    QVERIFY(peak(later, 0, beep) > peak(first, 0, beep) * 3);
    QVERIFY(peak(later, 0, beep) < 32767);
    // Continuous across chunks: frame n is the same however it is cut.
    QCOMPARE(AlarmPcm(1000, 10)[0], AlarmPcm(0, 1010)[2000]);
  }

  // ----- Wi-Fi -------------------------------------------------------------

  void ParsesScanResults() {
    const auto n = ParseScanResults(kScan);
    QCOMPARE(n.size(), std::size_t{4});  // one Home, no hidden network
    QCOMPARE(n[0].ssid, QStringLiteral("Home"));
    QCOMPARE(n[0].signal_dbm, -48);  // the stronger of the two
    QCOMPARE(n[1].ssid, QStringLiteral("Cafe Free"));
    QVERIFY(!n[1].secured);
    QCOMPARE(n[2].ssid, QString::fromUtf8("M\xc3\xbcller WLAN"));
    QVERIFY(n[2].secured);  // SAE
    QVERIFY(ParseScanResults(QStringLiteral("FAIL\n")).empty());
    QVERIFY(ParseScanResults({}).empty());
  }

  void JoinCommandsQuoteAndCheck() {
    const WifiNetwork home{QStringLiteral("Home"), -50, true};
    const QStringList c = JoinCommands(home, QStringLiteral("pa\"ss word"));
    QCOMPARE(c.first(), QStringLiteral("SET_NETWORK {id} ssid 486f6d65"));
    QVERIFY(c.contains(QStringLiteral("SET_NETWORK {id} psk \"pa\"ss word\"")));
    QCOMPARE(c.last(), QStringLiteral("SAVE_CONFIG"));
    QVERIFY(JoinCommands(home, QStringLiteral("short")).isEmpty());
    QVERIFY(JoinCommands(home, QString(64, QLatin1Char('x'))).isEmpty());
    QVERIFY(JoinCommands(home, QStringLiteral("new\nline12")).isEmpty());
    const QStringList open =
        JoinCommands({QStringLiteral("Cafe"), -60, false}, {});
    QVERIFY(open.contains(QStringLiteral("SET_NETWORK {id} key_mgmt NONE")));
  }

  void ConnectedSsidOnlyWhenCompleted() {
    QCOMPARE(ConnectedSsid(
                 QStringLiteral("bssid=x\nssid=Home\nwpa_state=COMPLETED\n")),
             std::optional<QString>{QStringLiteral("Home")});
    QVERIFY(
        !ConnectedSsid(QStringLiteral("ssid=Home\nwpa_state=ASSOCIATING\n")));
    QVERIFY(!ConnectedSsid(QStringLiteral("wpa_state=DISCONNECTED\n")));
  }

  void TypingAPasswordAndJoining() {
    ClockModel m;
    QVERIFY(m.Apply(Action::kOpenWifi, 0).wifi_scan);
    QCOMPARE(m.view().screen, Screen::kWifi);
    m.SetWifiNetworks(ParseScanResults(kScan));
    // An open network joins at once.
    const auto open = m.Apply(Action::kWifiPick, 0, 1);
    QVERIFY(open.wifi_join &&
            open.wifi_join->ssid == QStringLiteral("Cafe Free"));
    // A secured one asks for the password.
    QVERIFY(!m.Apply(Action::kWifiPick, 0, 0).wifi_join);
    QCOMPARE(m.view().screen, Screen::kWifiPassword);
    m.Apply(Action::kKeyShift, 0);
    m.Apply(Action::kKey, 0, 'S');
    QCOMPARE(m.view().keys, Keys::kLower);  // one capital only
    for (char ch : QByteArray{"ecret1!"}) m.Apply(Action::kKey, 0, ch);
    m.Apply(Action::kKey, 0, 'x');
    m.Apply(Action::kKeyBackspace, 0);
    QCOMPARE(m.view().password, QStringLiteral("Secret1!"));
    const auto join = m.Apply(Action::kWifiJoin, 0);
    QVERIFY(join.wifi_join && join.wifi_join->ssid == QStringLiteral("Home"));
    m.WifiJoined(QStringLiteral("Connecting to Home"));
    QCOMPARE(m.view().screen, Screen::kWifi);
    QVERIFY(m.view().password.isEmpty());
    // Too short: no join, a hint.
    m.Apply(Action::kWifiPick, 0, 0);
    m.Apply(Action::kKey, 0, 'a');
    QVERIFY(!m.Apply(Action::kWifiJoin, 0).wifi_join);
    // Back: password -> list -> settings; out-of-range picks do nothing.
    m.Apply(Action::kBack, 0);
    QCOMPARE(m.view().screen, Screen::kWifi);
    QVERIFY(!m.Apply(Action::kWifiPick, 0, 99).repaint);
    m.Apply(Action::kBack, 0);
    QCOMPARE(m.view().screen, Screen::kSettings);
  }

  void TappingKeysTypesThem() {
    ClockModel m;
    m.Apply(Action::kOpenWifi, 0);
    m.SetWifiNetworks(ParseScanResults(kScan));
    m.Apply(Action::kWifiPick, 0, 0);
    const QSizeF size{800, 480};
    for (const Button& b : Buttons(m.view(), size)) {
      if (b.action == Action::kKey && b.label == QStringLiteral("q")) {
        m.Tap(b.rect.center(), size, 0);
      }
    }
    QCOMPARE(m.view().password, QStringLiteral("q"));
  }

  // A fake wpa_supplicant: answers each request from a script.
  void WpaClientJoinsThroughTheSocket() {
    QTemporaryDir tmp;
    const QByteArray path = tmp.filePath(QStringLiteral("wlan0")).toLocal8Bit();
    const int server = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, path.constData(), path.size());
    QCOMPARE(::bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)),
             0);
    QStringList seen;
    std::thread fake{[&] {
      for (int i = 0; i < 7; ++i) {
        char buf[512];
        sockaddr_un from{};
        socklen_t len = sizeof(from);
        const auto n = ::recvfrom(server,
                                  buf,
                                  sizeof(buf),
                                  0,
                                  reinterpret_cast<sockaddr*>(&from),
                                  &len);
        if (n <= 0) return;
        const QString req = QString::fromUtf8(buf, n);
        seen << req;
        const QByteArray reply =
            req == QLatin1String("ADD_NETWORK") ? "3\n" : "OK\n";
        ::sendto(server,
                 reply.constData(),
                 reply.size(),
                 0,
                 reinterpret_cast<sockaddr*>(&from),
                 len);
      }
    }};
    WpaClient client{QString::fromLocal8Bit(path)};
    const QString error = client.Join({QStringLiteral("Home"), -50, true},
                                      QStringLiteral("password1"));
    fake.join();
    ::close(server);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(seen.size(), 7);
    QCOMPARE(seen[0], QStringLiteral("ADD_NETWORK"));
    QCOMPARE(seen[1], QStringLiteral("SET_NETWORK 3 ssid 486f6d65"));
    QCOMPARE(seen.last(), QStringLiteral("SAVE_CONFIG"));
    // No wpa_supplicant: no answer, no hang.
    WpaClient none{tmp.filePath(QStringLiteral("missing"))};
    QVERIFY(!none.Request(QStringLiteral("PING"), 100));
    QCOMPARE(none.Join({QStringLiteral("Home"), -50, true},
                       QStringLiteral("password1")),
             QStringLiteral("Wi-Fi is not available"));
  }

  void noSoundCardNoSound() {
    QTemporaryDir tmp;
    QVERIFY(FindPcm("aember-speaker", tmp.path().toStdString()).empty());
    QVERIFY(FindPcm("aember-speaker", "/nonexistent").empty());
    AlarmSound sound;
    sound.Start();  // no card in the test environment: nothing to play
    QVERIFY(!sound.playing() || FindPcm() != "");
    sound.Stop();
    QVERIFY(!sound.playing());
  }

  // ----- Bluetooth -----------------------------------------------------------

  void ParsesBlueZObjects() {
    const auto props =
        [](std::initializer_list<std::pair<QString, QVariant>> l) {
          QVariantMap m;
          for (const auto& [k, v] : l) m.insert(k, v);
          return m;
        };
    QVariantMap objects;
    objects[QStringLiteral("/org/bluez/hci1")] =
        QVariantMap{{QStringLiteral("org.bluez.Adapter1"),
                     props({{QStringLiteral("Powered"), false}})}};
    objects[QStringLiteral("/org/bluez/hci0")] =
        QVariantMap{{QStringLiteral("org.bluez.Adapter1"),
                     props({{QStringLiteral("Powered"), true},
                            {QStringLiteral("Discovering"), true}})}};
    objects[QStringLiteral("/org/bluez/hci0/dev_11")] = QVariantMap{
        {QStringLiteral("org.bluez.Device1"),
         props(
             {{QStringLiteral("Address"), QStringLiteral("11:22:33:44:55:66")},
              {QStringLiteral("Name"), QStringLiteral("Pixel 8")},
              {QStringLiteral("Alias"), QStringLiteral("Anna's phone")},
              {QStringLiteral("Icon"), QStringLiteral("phone")},
              {QStringLiteral("Paired"), true},
              {QStringLiteral("RSSI"), -48},
              {QStringLiteral("UUIDs"),
               QStringList{
                   QStringLiteral("00001116-0000-1000-8000-00805F9B34FB")}}})},
        {QStringLiteral("org.bluez.Network1"),
         props({{QStringLiteral("Connected"), true},
                {QStringLiteral("Interface"), QStringLiteral("bnep0")}})}};
    // Wrong types keep the defaults; no name: not listed.
    objects[QStringLiteral("/org/bluez/hci0/dev_77")] =
        QVariantMap{{QStringLiteral("org.bluez.Device1"),
                     props({{QStringLiteral("Address"),
                             QStringLiteral("77:88:99:AA:BB:CC")},
                            {QStringLiteral("Paired"), QStringLiteral("true")},
                            {QStringLiteral("RSSI"), QStringLiteral("-20")}})}};
    // Another adapter's device: ignored.
    objects[QStringLiteral("/org/bluez/hci1/dev_99")] = QVariantMap{
        {QStringLiteral("org.bluez.Device1"),
         props({{QStringLiteral("Name"), QStringLiteral("Other")}})}};

    const BtObjects o = ParseObjects(objects);
    QCOMPARE(o.adapter, QStringLiteral("/org/bluez/hci0"));
    QVERIFY(o.powered && o.discovering);
    QCOMPARE(o.devices.size(), std::size_t{2});
    const BtDevice& phone = o.devices[0];
    QCOMPARE(phone.name, QStringLiteral("Anna's phone"));
    QVERIFY(phone.named && phone.paired && phone.phone && phone.nap);
    QVERIFY(phone.online);
    QCOMPARE(phone.interface, QStringLiteral("bnep0"));
    QCOMPARE(phone.rssi, -48);
    const BtDevice& gadget = o.devices[1];
    QVERIFY(!gadget.paired && !gadget.named);
    QCOMPARE(gadget.rssi, -127);
    QCOMPARE(gadget.name, QStringLiteral("77:88:99:AA:BB:CC"));
    QCOMPARE(ListedDevices(o.devices).size(), std::size_t{1});
    QVERIFY(ParseObjects({}).adapter.isEmpty());
  }

  void ListsPhonesFirst() {
    BtDevice speaker = Phone("Speaker");
    speaker.phone = speaker.nap = false;
    speaker.rssi = -30;
    BtDevice near = Phone("Near");
    near.rssi = -40;
    BtDevice far = Phone("Far");
    far.rssi = -80;
    BtDevice paired = Phone("Paired", true);
    const auto listed = ListedDevices({speaker, far, near, paired});
    QStringList names;
    for (const BtDevice& d : listed) names << d.name;
    QCOMPARE(names,
             (QStringList{QStringLiteral("Paired"),
                          QStringLiteral("Near"),
                          QStringLiteral("Far"),
                          QStringLiteral("Speaker")}));
    QCOMPARE(PasskeyText(42917), QStringLiteral("042 917"));
    QCOMPARE(PasskeyText(999999), QStringLiteral("999 999"));
  }

  void SettingsKeepThePhone() {
    Settings s;
    s.phone = QStringLiteral("aa:bb:cc:dd:ee:ff");
    const auto back = SettingsFromJson(ToJson(Normalized(s)));
    QVERIFY(back);
    QCOMPARE(back->phone, QStringLiteral("AA:BB:CC:DD:EE:FF"));
    QVERIFY(
        SettingsFromJson(R"({"phone": "not an address"})")->phone.isEmpty());
    QVERIFY(!ToJson(Settings{}).contains("phone"));
  }

  void PairsAPhoneAndKeepsIt() {
    ClockModel m;
    BtState bt;
    bt.available = true;
    bt.devices = {Phone("Pixel 8")};
    QVERIFY(!m.SetBluetooth(bt));
    m.Apply(Action::kOpenSettings, 0);
    auto e = m.Apply(Action::kOpenBluetooth, 0);
    QCOMPARE(m.view().screen, Screen::kBluetooth);
    QCOMPARE(e.bt_scan, std::optional<bool>{true});
    bt.scanning = true;
    m.SetBluetooth(bt);
    e = m.Apply(Action::kBtPick, 0, 0);
    QCOMPARE(e.bt_pair, bt.devices[0].path);
    QCOMPARE(e.bt_scan, std::optional<bool>{false});
    QVERIFY(m.Apply(Action::kBtPick, 0, 7).bt_pair.isEmpty());

    bt.scanning = false;
    bt.passkey = 42917;
    bt.passkey_device = QStringLiteral("Pixel 8");
    m.SetBluetooth(bt);
    // While the passkey waits: only Same and Different.
    QCOMPARE(Buttons(m.view(), {800, 480}).size(), std::size_t{2});
    e = m.Apply(Action::kBtConfirm, 0);
    QCOMPARE(e.bt_confirm, std::optional<bool>{true});

    bt.passkey.reset();
    bt.devices[0].paired = bt.devices[0].online = true;
    bt.network = bt.devices[0].address;
    bt.network_name = bt.devices[0].name;
    QVERIFY(m.SetBluetooth(bt));  // saved: reconnect after a restart
    QCOMPARE(m.settings().phone, QStringLiteral("11:22:33:44:55:66"));
    QVERIFY(!m.SetBluetooth(bt));
    QVERIFY(m.Apply(Action::kBtPick, 0, 0).bt_connect.isEmpty());  // in use

    // A saved phone: Forget, not Scan; opening doesn't scan.
    m.Apply(Action::kBack, 0);
    QVERIFY(!m.Apply(Action::kOpenBluetooth, 0).bt_scan.has_value());
    e = m.Apply(Action::kBtForget, 0);
    QCOMPARE(e.bt_forget, QStringLiteral("11:22:33:44:55:66"));
    QVERIFY(e.save_settings);
    QVERIFY(m.settings().phone.isEmpty());
    m.Apply(Action::kBack, 0);
    QCOMPARE(m.view().screen, Screen::kSettings);
  }

  void BluetoothScreensFitEverySize() {
    for (const QSize& size : kSizes) {
      for (int variant = 0; variant < 3; ++variant) {
        View v = WifiView();
        v.screen = Screen::kBluetooth;
        if (variant == 1) {
          v.bt.passkey = 42917;
          v.bt.passkey_device = QStringLiteral("Pixel 8");
        }
        if (variant == 2) v.bt = BtState{};
        const auto b = Buttons(v, QSizeF{size});
        const QRectF frame{QPointF{0, 0}, QSizeF{size}};
        for (std::size_t i = 0; i < b.size(); ++i) {
          QVERIFY(frame.contains(b[i].rect));
          for (std::size_t j = i + 1; j < b.size(); ++j) {
            QVERIFY(!b[i].rect.intersects(b[j].rect));
          }
          QCOMPARE(HitTest(v, QSizeF{size}, b[i].rect.center()), b[i].action);
        }
        QImage image{size, QImage::Format_RGB32};
        QPainter p{&image};
        Paint(p, size, v);
        p.end();
        // AEMBER_CLOCK_SHOTS=<dir>: the frames, to look at.
        const QString shots = qEnvironmentVariable("AEMBER_CLOCK_SHOTS");
        if (!shots.isEmpty() && size == QSize{800, 480}) {
          image.save(
              QStringLiteral("%1/bluetooth-%2.png").arg(shots).arg(variant));
        }
        if (!shots.isEmpty() && size == QSize{800, 480} && variant == 0) {
          View settings = v;
          settings.screen = Screen::kSettings;
          QImage frame{size, QImage::Format_RGB32};
          QPainter sp{&frame};
          Paint(sp, size, settings);
          sp.end();
          frame.save(QStringLiteral("%1/settings.png").arg(shots));
        }
      }
    }
  }

  // The client against a fake bluetoothd (a D-Bus peer, the same calls).
  void BluezClientPairsAndConnects() {
    test::FakeBluez fake;
    QVERIFY(!fake.address().isEmpty());
    BluezClient client{fake.address(), false};
    const auto wait = [](const std::function<bool()>& done) {
      for (int i = 0; i < 400 && !done(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
      }
      return done();
    };
    QVERIFY(wait([&] { return client.State().available; }));
    QVERIFY(wait([&] { return fake.world().agent; }));  // DisplayYesNo

    client.Scan(true);
    QVERIFY(wait([&] { return !client.State().devices.empty(); }));
    QVERIFY(fake.world().powered);
    QCOMPARE(fake.world().transport, std::string{"bredr"});
    BtState s = client.State();
    QVERIFY(s.scanning);
    QCOMPARE(s.devices.size(), std::size_t{1});  // the nameless one: not
    QCOMPARE(s.devices[0].name, QStringLiteral("Pixel 8"));
    QVERIFY(s.devices[0].nap && s.devices[0].phone);

    // Different numbers: not paired.
    client.Pair(s.devices[0].path);
    QVERIFY(wait([&] { return client.State().passkey.has_value(); }));
    QCOMPARE(*client.State().passkey, test::FakeBluez::kPasskey);
    QCOMPARE(client.State().passkey_device, QStringLiteral("Pixel 8"));
    client.Confirm(false);
    QVERIFY(wait([&] {
      return client.State().status.startsWith(QLatin1String("Not paired"));
    }));
    QVERIFY(!fake.world().paired);

    // The same: paired, trusted, its internet in use.
    client.Pair(s.devices[0].path);
    QVERIFY(wait([&] { return client.State().passkey.has_value(); }));
    client.Confirm(true);
    QVERIFY(wait([&] { return !client.State().network.isEmpty(); }));
    s = client.State();
    QCOMPARE(s.network, QString::fromLatin1(test::FakeBluez::kPhoneAddress));
    QCOMPARE(s.network_name, QStringLiteral("Pixel 8"));
    QVERIFY(!s.passkey);
    QVERIFY(fake.world().paired && fake.world().trusted && fake.world().online);

    // Forget: unpaired, the internet gone.
    client.Forget(s.network);
    QVERIFY(wait([&] { return client.State().network.isEmpty(); }));
    QVERIFY(!fake.world().paired);
  }

  void BluezClientSaysWhenTetheringIsOff() {
    test::FakeBluez fake;
    fake.SetTethering(false);
    BluezClient client{fake.address(), false};
    const auto wait = [](const std::function<bool()>& done) {
      for (int i = 0; i < 400 && !done(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
      }
      return done();
    };
    QVERIFY(wait([&] { return fake.world().agent; }));
    client.Scan(true);
    QVERIFY(wait([&] { return !client.State().devices.empty(); }));
    client.Pair(client.State().devices[0].path);
    QVERIFY(wait([&] { return client.State().passkey.has_value(); }));
    client.Confirm(true);
    QVERIFY(wait([&] {
      return client.State().status.contains(QLatin1String("tethering"));
    }));
    QVERIFY(client.State().network.isEmpty());
    // Switched on: Connect (as the clock retries) brings it up.
    fake.SetTethering(true);
    client.Connect(QString::fromLatin1(test::FakeBluez::kPhoneAddress));
    QVERIFY(wait([&] { return !client.State().network.isEmpty(); }));
  }

  void BluezClientWithoutABus() {
    BluezClient client{QStringLiteral("unix:path=/nonexistent/bus"), true};
    std::this_thread::sleep_for(std::chrono::milliseconds{200});
    QVERIFY(!client.State().available);
    client.Scan(true);  // dropped, no crash
  }
};

QTEST_MAIN(ClockTest)
#include "test_clock.moc"
