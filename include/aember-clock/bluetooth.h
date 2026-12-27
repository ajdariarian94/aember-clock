/**
 * @file bluetooth.h
 * @brief Internet through a phone over Bluetooth (BlueZ, PAN NAP).
 *
 * The device runs aember's `bluetooth` package: bluetoothd on the D-Bus
 * system bus (/run/dbus/system_bus_socket, bound into the container). The
 * clock pairs with a phone (numeric comparison: the same six digits on both
 * screens), trusts it and connects to its network access point
 * (org.bluez.Network1.Connect("nap")); bluetoothd brings up bnep0 and
 * aember-netd takes an address on it (the board's network.json lists bnep0).
 * The phone needs "Bluetooth tethering" switched on.
 *
 * ParseObjects and ListedDevices are pure (tested); BluezClient talks to
 * bluetoothd with libdbus on a thread of its own and hands out snapshots.
 */
#pragma once

#include <QString>
#include <QVariantMap>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace aember::clock {

/// A Bluetooth device BlueZ knows (seen in a scan or paired before).
struct BtDevice {
  QString path;  ///< /org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF
  QString address;
  QString name;  ///< its alias; the address when it has no name
  bool named = false;
  bool paired = false;
  bool trusted = false;
  bool connected = false;  ///< the Bluetooth link
  bool nap = false;        ///< offers internet (PAN network access point)
  bool online = false;     ///< its internet is in use (Network1.Connected)
  QString interface;       ///< then: bnep0
  bool phone = false;      ///< BlueZ's icon says phone
  int rssi = -127;         ///< -127: not heard in the current scan

  bool operator==(const BtDevice&) const = default;
};

/// The first adapter and the devices under it.
struct BtObjects {
  QString adapter;  ///< its object path, empty: no adapter
  bool powered = false;
  bool discovering = false;
  std::vector<BtDevice> devices;
};

/// org.freedesktop.DBus.ObjectManager.GetManagedObjects' answer as
/// path -> interface -> property -> value (QVariantMap, QStringList for the
/// UUIDs) → the adapter and its devices. Lenient: missing or wrong-typed
/// properties keep their defaults.
BtObjects ParseObjects(const QVariantMap& objects);

/// The devices worth listing: named ones, and every paired one; phones and
/// network access points first, then connected, paired, the strongest.
std::vector<BtDevice> ListedDevices(std::vector<BtDevice> devices);

/// "042 917": a passkey as both screens show it.
QString PasskeyText(quint32 passkey);

/// What the clock shows and does with Bluetooth.
struct BtState {
  bool available = false;  ///< bluetoothd answers and has an adapter
  bool scanning = false;
  std::vector<BtDevice> devices;   ///< ListedDevices
  QString status;                  ///< "Pairing with …", an error, …
  std::optional<quint32> passkey;  ///< to confirm (the phone shows it too)
  QString passkey_device;          ///< whose
  QString network;  ///< the phone whose internet is in use (its address)
  QString network_name;

  bool operator==(const BtState&) const = default;
};

/// The settings row's text.
QString BtSummary(const BtState& state);

/// bluetoothd over libdbus. Every call returns at once; the work happens
/// on the client's thread and shows up in State().
class BluezClient {
 public:
  /// @p address: a D-Bus address; @p bus: a message bus (says Hello and
  /// owns no name) or, false, a direct peer connection (the tests' fake
  /// bluetoothd).
  explicit BluezClient(
      QString address = QStringLiteral("unix:path=/run/dbus/system_bus_socket"),
      bool bus = true);
  ~BluezClient();
  BluezClient(const BluezClient&) = delete;
  BluezClient& operator=(const BluezClient&) = delete;

  [[nodiscard]] BtState State() const;

  /// Discovery on (powers the adapter) or off.
  void Scan(bool on);
  /// Pair with @p path, trust it, then use its internet.
  void Pair(const QString& path);
  /// The answer to the passkey on screen.
  void Confirm(bool same);
  /// Use the internet of the paired phone at @p address (at start and when
  /// the connection dropped); nothing while one is up or being set up.
  void Connect(const QString& address);
  /// Disconnect from and unpair @p address.
  void Forget(const QString& address);

 private:
  enum class Job {
    kScanOn,
    kScanOff,
    kPair,
    kConfirm,
    kReject,
    kConnect,
    kForget
  };
  void Post(Job job, QString arg = {});
  void Run(std::stop_token stop);

  struct Impl;
  Impl* impl_;
  mutable std::mutex mutex_;
  BtState state_;
  std::deque<std::pair<Job, QString>> jobs_;
  std::jthread thread_;
};

}  // namespace aember::clock
