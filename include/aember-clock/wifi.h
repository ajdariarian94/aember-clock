/**
 * @file wifi.h
 * @brief Joining a Wi-Fi network through wpa_supplicant's control socket.
 *
 * The device runs aember's `wifi` package; its wpa_supplicant has
 * `ctrl_interface=/run/wpa_supplicant` and `update_config=1` on a writable
 * config (hardware/BOM.md). The container binds /run/wpa_supplicant. The
 * parsing and the command list are pure (tested); WpaClient only moves text.
 */
#pragma once

#include <QString>
#include <QStringList>
#include <optional>
#include <vector>

namespace aember::clock {

struct WifiNetwork {
  QString ssid;
  int signal_dbm = -100;
  bool secured = true;  ///< WPA/WPA2/WPA3/WEP: needs a password
};

/// SCAN_RESULTS' text → one entry per name (the strongest), hidden networks
/// left out, strongest first. wpa_supplicant's \xNN escapes are decoded.
std::vector<WifiNetwork> ParseScanResults(const QString& text);

/// The commands that join @p ssid, after ADD_NETWORK returned its id (`{id}`
/// stands for it): name, password (or none for an open network), select,
/// save. An empty list if the password can't be a WPA passphrase (8-63
/// characters).
QStringList JoinCommands(const WifiNetwork& network, const QString& password);

/// STATUS' text: the network joined (`wpa_state=COMPLETED`), if any.
std::optional<QString> ConnectedSsid(const QString& status);

/// Request/response on the control socket (a datagram socket; the reply
/// comes to an abstract address, which works across the container's mount
/// namespace as the clock shares the host's network namespace).
class WpaClient {
 public:
  /// @p path: e.g. /run/wpa_supplicant/wlan0; empty: the first socket there.
  explicit WpaClient(QString path = {});
  ~WpaClient();
  WpaClient(const WpaClient&) = delete;
  WpaClient& operator=(const WpaClient&) = delete;

  /// The reply, or nullopt (no wpa_supplicant, timeout).
  std::optional<QString> Request(const QString& command, int timeout_ms = 1500);

  /// Joins: ADD_NETWORK, then JoinCommands. An error text, or empty on OK.
  QString Join(const WifiNetwork& network, const QString& password);

 private:
  bool Open();
  QString path_;
  int fd_ = -1;
};

}  // namespace aember::clock
