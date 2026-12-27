/**
 * @file main.cpp
 * @brief aember-clock: a touch-screen alarm clock with the weather.
 *
 * linuxfb when /dev/fb0 is a framebuffer device, otherwise offscreen
 * (CI, `--screenshot`). Taps: Qt's evdev handlers on linuxfb; absolute
 * pointers its discovery misses (QEMU's usb-tablet) are handed to it here.
 * Environment variables set by the caller always win.
 */
#include <QDateTime>
#include <QGuiApplication>
#include <QTextStream>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include <aember-clock/clock-window.h>
#include <aember-clock/platform.h>

namespace {

constexpr std::string_view kUsage =
    "usage: aember-clock [--settings FILE] [--offline] [--at UTC_SECONDS]\n"
    "                    [--show alarm|settings]\n"
    "                    [--screenshot FILE.png [--size WxH] [--quit]]\n";

/// <prefix>/share/aember-clock/fonts next to <prefix>/bin/aember-clock.
/// An absolute @p argv0 wins over /proc/self/exe: started through a dynamic
/// loader (`aember-cli/run.py dev`), /proc/self/exe is the loader.
std::string FontDir(const char* argv0) {
  std::error_code ec;
  std::filesystem::path exe;
  if (argv0 != nullptr && argv0[0] == '/') {
    exe = argv0;
  } else {
    exe = std::filesystem::read_symlink("/proc/self/exe", ec);
  }
  if (ec || exe.empty()) return "/usr/share/aember-clock/fonts";
  return (exe.parent_path().parent_path() / "share" / "aember-clock" / "fonts")
      .string();
}

void Log(const QString& message) {
  QTextStream{stdout} << "aember-clock: " << message << Qt::endl;
}

}  // namespace

int main(int argc, char** argv) {
  aember::clock::WindowOptions options;
  std::optional<qint64> at;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--settings" && i + 1 < argc) {
      options.settings_path = QString::fromLocal8Bit(argv[++i]);
    } else if (arg == "--offline") {
      options.offline = true;
    } else if (arg == "--at" && i + 1 < argc) {
      bool ok = false;
      at = QByteArray{argv[++i]}.toLongLong(&ok);
      if (!ok) {
        QTextStream{stderr} << kUsage.data();
        return 2;
      }
    } else if (arg == "--show" && i + 1 < argc) {
      const std::string_view screen = argv[++i];
      if (screen == "alarm") {
        options.start = aember::clock::Action::kOpenAlarm;
      } else if (screen == "settings") {
        options.start = aember::clock::Action::kOpenSettings;
      } else {
        QTextStream{stderr} << kUsage.data();
        return 2;
      }
    } else if (arg == "--screenshot" && i + 1 < argc) {
      options.screenshot = QString::fromLocal8Bit(argv[++i]);
    } else if (arg == "--size" && i + 1 < argc) {
      const QList<QByteArray> wh = QByteArray{argv[++i]}.split('x');
      const int w = wh.size() == 2 ? wh[0].toInt() : 0;
      const int h = wh.size() == 2 ? wh[1].toInt() : 0;
      if (w <= 0 || h <= 0) {
        QTextStream{stderr} << kUsage.data();
        return 2;
      }
      options.screenshot_size = QSize{w, h};
    } else if (arg == "--quit") {
      options.quit_after_screenshot = true;
    } else if (arg == "--help" || arg == "-h") {
      QTextStream{stdout} << kUsage.data();
      return 0;
    } else {
      QTextStream{stderr} << kUsage.data();
      return 2;
    }
  }
  if (at) {
    // A frozen clock that still ticks: for screenshots and demos.
    const qint64 start = QDateTime::currentSecsSinceEpoch();
    const qint64 base = *at;
    options.now = [start, base] {
      return base + QDateTime::currentSecsSinceEpoch() - start;
    };
  }

  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
    const QByteArray platform =
        aember::clock::ChoosePlatform(QStringLiteral("/dev/fb0"));
    qputenv("QT_QPA_PLATFORM", platform);
    if (platform != "linuxfb") {
      Log(QStringLiteral("no framebuffer device /dev/fb0, drawing offscreen"));
    }
  }
  if (qEnvironmentVariableIsEmpty("QT_QPA_EVDEV_MOUSE_PARAMETERS")) {
    const QByteArray mouse = aember::clock::AbsolutePointerParameters(
        aember::clock::ScanInputs(QStringLiteral("/dev/input")));
    if (!mouse.isEmpty()) {
      qputenv("QT_QPA_EVDEV_MOUSE_PARAMETERS", mouse);
      Log(QStringLiteral("absolute pointer: %1")
              .arg(QString::fromLocal8Bit(mouse)));
    }
  }
  if (qEnvironmentVariableIsEmpty("QT_QPA_FONTDIR")) {
    qputenv("QT_QPA_FONTDIR", QByteArray::fromStdString(FontDir(argv[0])));
  }

  QGuiApplication app{argc, argv};
  aember::clock::ClockWindow window{std::move(options)};
  window.resize(800, 480);  // offscreen; linuxfb is full screen anyway
  window.showFullScreen();
  return app.exec();
}
