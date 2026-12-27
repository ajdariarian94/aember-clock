/**
 * @file platform.cpp
 * @brief Framebuffer check and evdev scan (see platform.h).
 */
#include <QDir>
#include <QStringList>
#include <array>
#include <filesystem>

#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <aember-clock/ioctl.h>
#include <aember-clock/platform.h>

namespace aember::clock {

namespace {

constexpr std::size_t kBitsPerLong = sizeof(unsigned long) * 8;

template <std::size_t Bits>
using BitSet =
    std::array<unsigned long, (Bits + kBitsPerLong - 1) / kBitsPerLong>;

template <std::size_t Bits>
bool Test(const BitSet<Bits>& bits, unsigned bit) {
  return (bits.at(bit / kBitsPerLong) >> (bit % kBitsPerLong)) & 1UL;
}

}  // namespace

QByteArray ChoosePlatform(const QString& framebuffer) {
  struct stat st {};
  const bool device = ::stat(framebuffer.toLocal8Bit().constData(), &st) == 0 &&
                      S_ISCHR(st.st_mode);
  return device ? QByteArrayLiteral("linuxfb") : QByteArrayLiteral("offscreen");
}

std::vector<InputCaps> ScanInputs(const QString& dir) {
  std::vector<InputCaps> out;
  const QStringList names = QDir{dir}.entryList(
      {QStringLiteral("event*")}, QDir::Files | QDir::System, QDir::Name);
  for (const QString& name : names) {
    const QString path = dir + QLatin1Char('/') + name;
    const int fd =
        ::open(path.toLocal8Bit().constData(), O_RDONLY | O_NONBLOCK);
    if (fd < 0) continue;
    BitSet<ABS_CNT> abs{};
    BitSet<KEY_CNT> key{};
    const bool ok =
        Ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs)), abs.data()) >= 0 &&
        Ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(key)), key.data()) >= 0;
    ::close(fd);
    if (!ok) continue;
    out.push_back({path,
                   Test<ABS_CNT>(abs, ABS_X) && Test<ABS_CNT>(abs, ABS_Y),
                   Test<KEY_CNT>(key, BTN_TOUCH),
                   Test<KEY_CNT>(key, BTN_LEFT)});
  }
  return out;
}

QByteArray AbsolutePointerParameters(const std::vector<InputCaps>& inputs) {
  QStringList parts;
  for (const InputCaps& in : inputs) {
    if (in.abs_xy && in.btn_left && !in.btn_touch) parts << in.path;
  }
  if (parts.isEmpty()) return {};
  parts << QStringLiteral("abs");
  return parts.join(QLatin1Char(':')).toLocal8Bit();
}

std::string FontDir(const char* argv0, const std::string& self_exe) {
  std::filesystem::path exe;
  if (argv0 != nullptr && argv0[0] == '/') {
    exe = argv0;
  } else if (!self_exe.empty()) {
    exe = self_exe;
  } else {
    return "/usr/share/aember-clock/fonts";
  }
  return (exe.parent_path().parent_path() / "share" / "aember-clock" / "fonts")
      .string();
}

}  // namespace aember::clock
