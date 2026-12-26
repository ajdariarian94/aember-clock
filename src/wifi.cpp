/**
 * @file wifi.cpp
 * @brief wpa_supplicant control socket (see wifi.h).
 */
#include <QDir>
#include <algorithm>
#include <array>
#include <cstring>

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <aember-clock/wifi.h>

namespace aember::clock {

namespace {

/// wpa_supplicant prints SSIDs with printf_encode: \\, \", \e, \n, \r, \t
/// and \xNN for anything else outside printable ASCII.
QString DecodeSsid(const QString& text) {
  const QByteArray in = text.toUtf8();
  QByteArray out;
  for (qsizetype i = 0; i < in.size(); ++i) {
    if (in[i] != '\\' || i + 1 >= in.size()) {
      out += in[i];
      continue;
    }
    const char c = in[++i];
    switch (c) {
      case 'n':
        out += '\n';
        break;
      case 'r':
        out += '\r';
        break;
      case 't':
        out += '\t';
        break;
      case 'e':
        out += '\033';
        break;
      case 'x':
        if (i + 2 < in.size()) {
          bool ok = false;
          const int v = in.mid(i + 1, 2).toInt(&ok, 16);
          if (ok) {
            out += static_cast<char>(v);
            i += 2;
            break;
          }
        }
        out += "\\x";
        break;
      default:
        out += c;
    }
  }
  return QString::fromUtf8(out);
}

QString Hex(const QString& text) {
  return QString::fromLatin1(text.toUtf8().toHex());
}

}  // namespace

std::vector<WifiNetwork> ParseScanResults(const QString& text) {
  std::vector<WifiNetwork> networks;
  for (const QString& line : text.split(QLatin1Char('\n'))) {
    const QStringList f = line.split(QLatin1Char('\t'));
    if (f.size() < 5) continue;  // the header, or not a result
    bool ok = false;
    const int signal = f[2].toInt(&ok);
    if (!ok) continue;
    const QString ssid = DecodeSsid(f.mid(4).join(QLatin1Char('\t')));
    if (ssid.isEmpty() || ssid.contains(QChar(0))) continue;  // hidden
    const bool secured = f[3].contains(QLatin1String("WPA")) ||
                         f[3].contains(QLatin1String("WEP")) ||
                         f[3].contains(QLatin1String("SAE"));
    const auto same = std::ranges::find(networks, ssid, &WifiNetwork::ssid);
    if (same == networks.end()) {
      networks.push_back({ssid, signal, secured});
    } else if (signal > same->signal_dbm) {
      *same = {ssid, signal, secured};
    }
  }
  std::ranges::stable_sort(networks, std::greater{}, &WifiNetwork::signal_dbm);
  return networks;
}

QStringList JoinCommands(const WifiNetwork& network, const QString& password) {
  QStringList c{
      QStringLiteral("SET_NETWORK {id} ssid %1").arg(Hex(network.ssid))};
  if (network.secured) {
    // A passphrase is 8-63 printable ASCII characters; wpa_supplicant takes
    // it quoted (a '"' inside is fine: it reads up to the last quote).
    const bool printable = std::ranges::all_of(password, [](QChar ch) {
      return ch.unicode() >= 32 && ch.unicode() < 127;
    });
    if (password.size() < 8 || password.size() > 63 || !printable) return {};
    c << QStringLiteral("SET_NETWORK {id} psk \"%1\"").arg(password)
      << QStringLiteral("SET_NETWORK {id} key_mgmt WPA-PSK SAE")
      << QStringLiteral("SET_NETWORK {id} ieee80211w 1");
  } else {
    c << QStringLiteral("SET_NETWORK {id} key_mgmt NONE");
  }
  c << QStringLiteral("SELECT_NETWORK {id}") << QStringLiteral("SAVE_CONFIG");
  return c;
}

std::optional<QString> ConnectedSsid(const QString& status) {
  QString state;
  QString ssid;
  for (const QString& line : status.split(QLatin1Char('\n'))) {
    if (line.startsWith(QLatin1String("wpa_state="))) state = line.mid(10);
    if (line.startsWith(QLatin1String("ssid="))) ssid = DecodeSsid(line.mid(5));
  }
  if (state != QLatin1String("COMPLETED") || ssid.isEmpty())
    return std::nullopt;
  return ssid;
}

WpaClient::WpaClient(QString path) : path_{std::move(path)} {}

WpaClient::~WpaClient() {
  if (fd_ >= 0) ::close(fd_);
}

bool WpaClient::Open() {
  if (fd_ >= 0) return true;
  QString path = path_;
  if (path.isEmpty()) {
    const QDir dir{QStringLiteral("/run/wpa_supplicant")};
    const QStringList entries =
        dir.entryList(QDir::System | QDir::NoDotAndDotDot, QDir::Name);
    if (entries.isEmpty()) return false;
    path = dir.filePath(entries.first());
  }
  const int fd = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
  if (fd < 0) return false;
  // Autobind: an abstract address the kernel picks.
  sockaddr_un local{};
  local.sun_family = AF_UNIX;
  sockaddr_un remote{};
  remote.sun_family = AF_UNIX;
  const QByteArray p = path.toLocal8Bit();
  if (p.size() >= static_cast<qsizetype>(sizeof(remote.sun_path)) ||
      ::bind(fd, reinterpret_cast<sockaddr*>(&local), sizeof(sa_family_t)) !=
          0) {
    ::close(fd);
    return false;
  }
  std::memcpy(remote.sun_path, p.constData(), p.size());
  if (::connect(fd, reinterpret_cast<sockaddr*>(&remote), sizeof(remote)) !=
      0) {
    ::close(fd);
    return false;
  }
  fd_ = fd;
  return true;
}

std::optional<QString> WpaClient::Request(const QString& command,
                                          int timeout_ms) {
  if (!Open()) return std::nullopt;
  const QByteArray out = command.toUtf8();
  if (::send(fd_, out.constData(), out.size(), 0) < 0) {
    ::close(fd_);
    fd_ = -1;  // wpa_supplicant restarted: open again next time
    return std::nullopt;
  }
  std::array<char, 8192> buf{};
  while (true) {
    pollfd pfd{fd_, POLLIN, 0};
    if (::poll(&pfd, 1, timeout_ms) <= 0) return std::nullopt;
    const auto n = ::recv(fd_, buf.data(), buf.size() - 1, 0);
    if (n <= 0) return std::nullopt;
    // Unsolicited events start with '<' (we never ATTACH, but be safe).
    if (buf[0] == '<') continue;
    return QString::fromUtf8(buf.data(), n);
  }
}

QString WpaClient::Join(const WifiNetwork& network, const QString& password) {
  const QStringList commands = JoinCommands(network, password);
  if (commands.isEmpty()) {
    return QStringLiteral("The password needs 8 to 63 characters");
  }
  const auto id = Request(QStringLiteral("ADD_NETWORK"));
  bool ok = false;
  const int n = id ? id->trimmed().toInt(&ok) : -1;
  if (!ok) return QStringLiteral("Wi-Fi is not available");
  for (QString c : commands) {
    c.replace(QLatin1String("{id}"), QString::number(n));
    const auto reply = Request(c);
    if (!reply || reply->trimmed() != QLatin1String("OK")) {
      // SAVE_CONFIG fails on a read-only config: joined, but not kept.
      if (c == QLatin1String("SAVE_CONFIG")) {
        return QStringLiteral("Joined, but not saved (read-only config)");
      }
      Request(QStringLiteral("REMOVE_NETWORK %1").arg(n));
      return QStringLiteral("Wi-Fi refused the settings");
    }
  }
  return {};
}

}  // namespace aember::clock
