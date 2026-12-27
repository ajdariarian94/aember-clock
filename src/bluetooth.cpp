#include <QStringList>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <tuple>

#include <dbus/dbus.h>

#include <aember-clock/bluetooth.h>

namespace aember::clock {

namespace {

constexpr auto kBluez = "org.bluez";
constexpr auto kAdapter = "org.bluez.Adapter1";
constexpr auto kDevice = "org.bluez.Device1";
constexpr auto kNetwork = "org.bluez.Network1";
constexpr auto kAgentIface = "org.bluez.Agent1";
constexpr auto kAgentPath = "/aember/clock/agent";
constexpr auto kNapUuid = "00001116-0000-1000-8000-00805f9b34fb";
constexpr auto kRejected = "org.bluez.Error.Rejected";

constexpr int kPairTimeoutMs = 60000;  // the user confirms on two screens
constexpr int kConnectTimeoutMs = 30000;
constexpr int kCallTimeoutMs = 5000;
constexpr auto kRefresh = std::chrono::milliseconds{1000};
constexpr auto kReopen = std::chrono::seconds{5};

bool BoolOf(const QVariantMap& m, const char* key, bool fallback = false) {
  const QVariant v = m.value(QLatin1String(key));
  return v.typeId() == QMetaType::Bool ? v.toBool() : fallback;
}

QString TextOf(const QVariantMap& m, const char* key) {
  const QVariant v = m.value(QLatin1String(key));
  return v.typeId() == QMetaType::QString ? v.toString() : QString{};
}

}  // namespace

// ---------------------------------------------------------------------------
// Pure
// ---------------------------------------------------------------------------

BtObjects ParseObjects(const QVariantMap& objects) {
  BtObjects out;
  // QVariantMap is sorted: the first adapter is hci0.
  for (auto it = objects.begin(); it != objects.end(); ++it) {
    const QVariantMap ifaces = it.value().toMap();
    const QVariantMap a = ifaces.value(QLatin1String(kAdapter)).toMap();
    if (ifaces.contains(QLatin1String(kAdapter))) {
      out.adapter = it.key();
      out.powered = BoolOf(a, "Powered");
      out.discovering = BoolOf(a, "Discovering");
      break;
    }
  }
  if (out.adapter.isEmpty()) return out;
  const QString prefix = out.adapter + QLatin1Char('/');
  for (auto it = objects.begin(); it != objects.end(); ++it) {
    if (!it.key().startsWith(prefix)) continue;
    const QVariantMap ifaces = it.value().toMap();
    if (!ifaces.contains(QLatin1String(kDevice))) continue;
    const QVariantMap d = ifaces.value(QLatin1String(kDevice)).toMap();
    BtDevice dev;
    dev.path = it.key();
    dev.address = TextOf(d, "Address");
    dev.named = !TextOf(d, "Name").isEmpty();
    dev.name = TextOf(d, "Alias");
    if (dev.name.isEmpty()) dev.name = TextOf(d, "Name");
    if (dev.name.isEmpty()) dev.name = dev.address;
    dev.paired = BoolOf(d, "Paired");
    dev.trusted = BoolOf(d, "Trusted");
    dev.connected = BoolOf(d, "Connected");
    dev.phone = TextOf(d, "Icon").startsWith(QLatin1String("phone"));
    const QVariant rssi = d.value(QLatin1String("RSSI"));
    bool ok = false;
    const int r = rssi.toInt(&ok);
    if (rssi.isValid() && ok && rssi.typeId() != QMetaType::QString) {
      dev.rssi = r;
    }
    const QStringList uuids = d.value(QLatin1String("UUIDs")).toStringList();
    dev.nap = uuids.contains(QLatin1String(kNapUuid), Qt::CaseInsensitive);
    if (ifaces.contains(QLatin1String(kNetwork))) {
      const QVariantMap n = ifaces.value(QLatin1String(kNetwork)).toMap();
      dev.online = BoolOf(n, "Connected");
      if (dev.online) dev.interface = TextOf(n, "Interface");
    }
    out.devices.push_back(std::move(dev));
  }
  return out;
}

std::vector<BtDevice> ListedDevices(std::vector<BtDevice> devices) {
  std::erase_if(devices,
                [](const BtDevice& d) { return !d.named && !d.paired; });
  const auto key = [](const BtDevice& d) {
    return std::tuple{!(d.phone || d.nap),
                      !d.online,
                      !d.connected,
                      !d.paired,
                      -d.rssi,
                      d.name.toLower()};
  };
  std::ranges::stable_sort(devices, {}, key);
  return devices;
}

QString PasskeyText(quint32 passkey) {
  char text[16];
  std::snprintf(text, sizeof text, "%06u", passkey % 1000000);
  return QStringLiteral("%1 %2").arg(QLatin1String(text, 3),
                                     QLatin1String(text + 3, 3));
}

QString BtSummary(const BtState& s) {
  return s.network.isEmpty() ? QStringLiteral("Phone") : s.network_name;
}

// ---------------------------------------------------------------------------
// The client
// ---------------------------------------------------------------------------

namespace {

/// A D-Bus value as a QVariant (maps for dictionaries, string lists for
/// arrays of strings or paths, lists otherwise).
QVariant Read(DBusMessageIter* it) {
  const int type = dbus_message_iter_get_arg_type(it);
  switch (type) {
    case DBUS_TYPE_BOOLEAN: {
      dbus_bool_t b = FALSE;
      dbus_message_iter_get_basic(it, &b);
      return QVariant{b != FALSE};
    }
    case DBUS_TYPE_BYTE: {
      unsigned char v = 0;
      dbus_message_iter_get_basic(it, &v);
      return QVariant{static_cast<int>(v)};
    }
    case DBUS_TYPE_INT16: {
      dbus_int16_t v = 0;
      dbus_message_iter_get_basic(it, &v);
      return QVariant{static_cast<int>(v)};
    }
    case DBUS_TYPE_UINT16: {
      dbus_uint16_t v = 0;
      dbus_message_iter_get_basic(it, &v);
      return QVariant{static_cast<int>(v)};
    }
    case DBUS_TYPE_INT32: {
      dbus_int32_t v = 0;
      dbus_message_iter_get_basic(it, &v);
      return QVariant{static_cast<int>(v)};
    }
    case DBUS_TYPE_UINT32: {
      dbus_uint32_t v = 0;
      dbus_message_iter_get_basic(it, &v);
      return QVariant{static_cast<qlonglong>(v)};
    }
    case DBUS_TYPE_INT64: {
      dbus_int64_t v = 0;
      dbus_message_iter_get_basic(it, &v);
      return QVariant{static_cast<qlonglong>(v)};
    }
    case DBUS_TYPE_UINT64: {
      dbus_uint64_t v = 0;
      dbus_message_iter_get_basic(it, &v);
      return QVariant{static_cast<qulonglong>(v)};
    }
    case DBUS_TYPE_DOUBLE: {
      double v = 0;
      dbus_message_iter_get_basic(it, &v);
      return QVariant{v};
    }
    case DBUS_TYPE_STRING:
    case DBUS_TYPE_OBJECT_PATH:
    case DBUS_TYPE_SIGNATURE: {
      const char* v = nullptr;
      dbus_message_iter_get_basic(it, &v);
      return QVariant{QString::fromUtf8(v ? v : "")};
    }
    case DBUS_TYPE_VARIANT: {
      DBusMessageIter sub;
      dbus_message_iter_recurse(it, &sub);
      return Read(&sub);
    }
    case DBUS_TYPE_ARRAY: {
      const int element = dbus_message_iter_get_element_type(it);
      DBusMessageIter sub;
      dbus_message_iter_recurse(it, &sub);
      if (element == DBUS_TYPE_DICT_ENTRY) {
        QVariantMap map;
        for (; dbus_message_iter_get_arg_type(&sub) == DBUS_TYPE_DICT_ENTRY;
             dbus_message_iter_next(&sub)) {
          DBusMessageIter entry;
          dbus_message_iter_recurse(&sub, &entry);
          const QString k = Read(&entry).toString();
          dbus_message_iter_next(&entry);
          map.insert(k, Read(&entry));
        }
        return map;
      }
      if (element == DBUS_TYPE_STRING || element == DBUS_TYPE_OBJECT_PATH) {
        QStringList list;
        for (; dbus_message_iter_get_arg_type(&sub) != DBUS_TYPE_INVALID;
             dbus_message_iter_next(&sub)) {
          list << Read(&sub).toString();
        }
        return list;
      }
      QVariantList list;
      for (; dbus_message_iter_get_arg_type(&sub) != DBUS_TYPE_INVALID;
           dbus_message_iter_next(&sub)) {
        list << Read(&sub);
      }
      return list;
    }
    case DBUS_TYPE_STRUCT: {
      QVariantList list;
      DBusMessageIter sub;
      dbus_message_iter_recurse(it, &sub);
      for (; dbus_message_iter_get_arg_type(&sub) != DBUS_TYPE_INVALID;
           dbus_message_iter_next(&sub)) {
        list << Read(&sub);
      }
      return list;
    }
    default:
      return {};
  }
}

/// An error reply's text ("" for a normal reply).
QString ErrorText(DBusMessage* reply) {
  if (!reply) return QStringLiteral("no answer");
  if (dbus_message_get_type(reply) != DBUS_MESSAGE_TYPE_ERROR) return {};
  const char* text = nullptr;
  if (dbus_message_get_args(
          reply, nullptr, DBUS_TYPE_STRING, &text, DBUS_TYPE_INVALID) &&
      text && *text) {
    return QString::fromUtf8(text);
  }
  const char* name = dbus_message_get_error_name(reply);
  return QString::fromUtf8(name ? name : "error");
}

QString ErrorName(DBusMessage* reply) {
  const char* name = reply ? dbus_message_get_error_name(reply) : nullptr;
  return QString::fromUtf8(name ? name : "");
}

void AppendVariantBool(DBusMessageIter* it, bool value) {
  DBusMessageIter v;
  dbus_message_iter_open_container(
      it, DBUS_TYPE_VARIANT, DBUS_TYPE_BOOLEAN_AS_STRING, &v);
  dbus_bool_t b = value ? TRUE : FALSE;
  dbus_message_iter_append_basic(&v, DBUS_TYPE_BOOLEAN, &b);
  dbus_message_iter_close_container(it, &v);
}

}  // namespace

struct BluezClient::Impl {
  QString address;
  bool bus = true;
  DBusConnection* conn = nullptr;
  bool agent = false;  ///< registered with bluetoothd
  BtObjects objects;
  QString busy;                    ///< the device being paired or connected
  DBusMessage* confirm = nullptr;  ///< RequestConfirmation, unanswered
  bool refreshing = false;
  std::chrono::steady_clock::time_point next_refresh{};
  std::chrono::steady_clock::time_point next_open{};

  struct Pending {
    DBusPendingCall* call;
    std::function<void(DBusMessage*)> done;
  };
  std::vector<Pending> pending;
};

BluezClient::BluezClient(QString address, bool bus) : impl_(new Impl) {
  dbus_threads_init_default();
  impl_->address = std::move(address);
  impl_->bus = bus;
  thread_ = std::jthread{[this](std::stop_token st) { Run(std::move(st)); }};
}

BluezClient::~BluezClient() {
  thread_.request_stop();
  if (thread_.joinable()) thread_.join();
  for (auto& p : impl_->pending) {
    dbus_pending_call_cancel(p.call);
    dbus_pending_call_unref(p.call);
  }
  if (impl_->confirm) dbus_message_unref(impl_->confirm);
  if (impl_->conn) {
    dbus_connection_close(impl_->conn);
    dbus_connection_unref(impl_->conn);
  }
  delete impl_;
}

BtState BluezClient::State() const {
  std::lock_guard lock{mutex_};
  return state_;
}

void BluezClient::Post(Job job, QString arg) {
  std::lock_guard lock{mutex_};
  jobs_.emplace_back(job, std::move(arg));
}

void BluezClient::Scan(bool on) {
  Post(on ? Job::kScanOn : Job::kScanOff);
}
void BluezClient::Pair(const QString& path) {
  Post(Job::kPair, path);
}
void BluezClient::Confirm(bool same) {
  Post(same ? Job::kConfirm : Job::kReject);
}
void BluezClient::Connect(const QString& address) {
  Post(Job::kConnect, address);
}
void BluezClient::Forget(const QString& address) {
  Post(Job::kForget, address);
}

void BluezClient::Run(std::stop_token stop) {
  Impl& d = *impl_;
  const auto set = [this](auto&& change) {
    std::lock_guard lock{mutex_};
    change(state_);
  };
  const auto name_of = [&d](const QString& path) {
    for (const BtDevice& dev : d.objects.devices) {
      if (dev.path == path) return dev.name;
    }
    return path.section(QLatin1Char('/'), -1);
  };
  const auto path_of = [&d](const QString& address) -> const BtDevice* {
    for (const BtDevice& dev : d.objects.devices) {
      if (dev.address.compare(address, Qt::CaseInsensitive) == 0) return &dev;
    }
    return nullptr;
  };

  // A method call to bluetoothd; @p args appends the arguments.
  const auto call = [&d](const QString& path,
                         const char* iface,
                         const char* method,
                         const std::function<void(DBusMessageIter*)>& args,
                         int timeout_ms,
                         std::function<void(DBusMessage*)>
                             done) {
    if (!d.conn) return;
    DBusMessage* msg = dbus_message_new_method_call(
        kBluez, path.toUtf8().constData(), iface, method);
    if (!msg) return;
    if (args) {
      DBusMessageIter it;
      dbus_message_iter_init_append(msg, &it);
      args(&it);
    }
    DBusPendingCall* pending = nullptr;
    if (dbus_connection_send_with_reply(d.conn, msg, &pending, timeout_ms) &&
        pending) {
      d.pending.push_back({pending, std::move(done)});
    }
    dbus_message_unref(msg);
  };
  const auto set_bool = [&call](const QString& path,
                                const char* iface,
                                const char* prop,
                                bool value) {
    call(
        path,
        "org.freedesktop.DBus.Properties",
        "Set",
        [&](DBusMessageIter* it) {
          const char* i = iface;
          const char* p = prop;
          dbus_message_iter_append_basic(it, DBUS_TYPE_STRING, &i);
          dbus_message_iter_append_basic(it, DBUS_TYPE_STRING, &p);
          AppendVariantBool(it, value);
        },
        kCallTimeoutMs,
        [](DBusMessage*) {});
  };
  const auto object_arg = [](const QString& path) {
    return [bytes = path.toUtf8()](DBusMessageIter* it) {
      const char* p = bytes.constData();
      dbus_message_iter_append_basic(it, DBUS_TYPE_OBJECT_PATH, &p);
    };
  };

  const auto refresh = [&] {
    if (d.refreshing) return;
    d.refreshing = true;
    call(QStringLiteral("/"),
         "org.freedesktop.DBus.ObjectManager",
         "GetManagedObjects",
         {},
         kCallTimeoutMs,
         [&, this](DBusMessage* reply) {
           d.refreshing = false;
           QVariantMap tree;
           const bool ok = reply && ErrorText(reply).isEmpty();
           if (ok) {
             DBusMessageIter it;
             if (dbus_message_iter_init(reply, &it)) tree = Read(&it).toMap();
           }
           d.objects = ok ? ParseObjects(tree) : BtObjects{};
           if (!ok) d.agent = false;  // bluetoothd gone: register again
           const BtObjects& o = d.objects;
           set([&](BtState& s) {
             s.available = !o.adapter.isEmpty();
             s.scanning = o.discovering;
             s.devices = ListedDevices(o.devices);
             s.network.clear();
             s.network_name.clear();
             for (const BtDevice& dev : o.devices) {
               if (dev.online) {
                 s.network = dev.address;
                 s.network_name = dev.name;
               }
             }
           });
           if (ok && !d.agent) {
             d.agent = true;
             const auto agent = QString::fromLatin1(kAgentPath);
             call(
                 QStringLiteral("/org/bluez"),
                 "org.bluez.AgentManager1",
                 "RegisterAgent",
                 [bytes = agent.toUtf8()](DBusMessageIter* it) {
                   const char* p = bytes.constData();
                   const char* cap = "DisplayYesNo";
                   dbus_message_iter_append_basic(
                       it, DBUS_TYPE_OBJECT_PATH, &p);
                   dbus_message_iter_append_basic(it, DBUS_TYPE_STRING, &cap);
                 },
                 kCallTimeoutMs,
                 [&, agent](DBusMessage* r) {
                   if (!ErrorText(r).isEmpty() &&
                       ErrorName(r) !=
                           QLatin1String("org.bluez.Error.AlreadyExists")) {
                     d.agent = false;
                     return;
                   }
                   call(QStringLiteral("/org/bluez"),
                        "org.bluez.AgentManager1",
                        "RequestDefaultAgent",
                        object_arg(agent),
                        kCallTimeoutMs,
                        [](DBusMessage*) {});
                 });
           }
         });
  };

  // The phone's internet: Network1.Connect("nap") → bnep0.
  const auto connect_nap = [&, this](const QString& path) {
    d.busy = path;
    const QString name = name_of(path);
    set([&](BtState& s) {
      s.status = QStringLiteral("Connecting to %1").arg(name);
    });
    call(
        path,
        kNetwork,
        "Connect",
        [](DBusMessageIter* it) {
          const char* role = "nap";
          dbus_message_iter_append_basic(it, DBUS_TYPE_STRING, &role);
        },
        kConnectTimeoutMs,
        [&, this, name](DBusMessage* reply) {
          d.busy.clear();
          const QString error = ErrorText(reply);
          set([&](BtState& s) {
            s.status =
                error.isEmpty()
                    ? QStringLiteral("Internet through %1").arg(name)
                    : QStringLiteral(
                          "%1: no internet (switch on Bluetooth tethering)")
                          .arg(name);
          });
          d.next_refresh = {};
        });
  };

  // Agent requests from bluetoothd: numeric comparison while pairing.
  struct Context {
    BluezClient* self;
    Impl* d;
    std::function<QString(const QString&)> name_of;
  };
  Context context{this, &d, name_of};
  const DBusObjectPathVTable vtable{
      nullptr,
      [](DBusConnection* conn,
         DBusMessage* msg,
         void* data) -> DBusHandlerResult {
        auto& c = *static_cast<Context*>(data);
        if (!dbus_message_has_interface(msg, kAgentIface)) {
          return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        }
        const char* member = dbus_message_get_member(msg);
        const QString m = QString::fromLatin1(member ? member : "");
        DBusMessage* reply = nullptr;
        if (m == QLatin1String("RequestConfirmation")) {
          const char* device = nullptr;
          dbus_uint32_t passkey = 0;
          if (!dbus_message_get_args(msg,
                                     nullptr,
                                     DBUS_TYPE_OBJECT_PATH,
                                     &device,
                                     DBUS_TYPE_UINT32,
                                     &passkey,
                                     DBUS_TYPE_INVALID)) {
            reply = dbus_message_new_error(msg, kRejected, "bad arguments");
          } else {
            if (c.d->confirm) {  // a new one replaces an old one
              DBusMessage* old =
                  dbus_message_new_error(c.d->confirm, kRejected, "replaced");
              dbus_connection_send(conn, old, nullptr);
              dbus_message_unref(old);
              dbus_message_unref(c.d->confirm);
            }
            c.d->confirm = dbus_message_ref(msg);
            const QString name = c.name_of(QString::fromUtf8(device));
            std::lock_guard lock{c.self->mutex_};
            c.self->state_.passkey = passkey;
            c.self->state_.passkey_device = name;
            return DBUS_HANDLER_RESULT_HANDLED;  // answered by Confirm()
          }
        } else if (m == QLatin1String("Cancel")) {
          if (c.d->confirm) {
            dbus_message_unref(c.d->confirm);
            c.d->confirm = nullptr;
          }
          {
            std::lock_guard lock{c.self->mutex_};
            c.self->state_.passkey.reset();
            c.self->state_.status = QStringLiteral("Pairing cancelled");
          }
          reply = dbus_message_new_method_return(msg);
        } else if (m == QLatin1String("RequestAuthorization") ||
                   m == QLatin1String("AuthorizeService")) {
          // Only while the clock itself is pairing or connecting.
          reply = c.d->busy.isEmpty()
                      ? dbus_message_new_error(msg, kRejected, "not pairing")
                      : dbus_message_new_method_return(msg);
        } else if (m == QLatin1String("Release") ||
                   m == QLatin1String("DisplayPasskey") ||
                   m == QLatin1String("DisplayPinCode")) {
          reply = dbus_message_new_method_return(msg);
        } else {  // RequestPinCode, RequestPasskey: no keyboard for those
          reply = dbus_message_new_error(msg, kRejected, "not supported");
        }
        if (reply) {
          dbus_connection_send(conn, reply, nullptr);
          dbus_message_unref(reply);
        }
        return DBUS_HANDLER_RESULT_HANDLED;
      },
      nullptr,
      nullptr,
      nullptr,
      nullptr};

  const auto close = [&] {
    for (auto& p : d.pending) {
      dbus_pending_call_cancel(p.call);
      dbus_pending_call_unref(p.call);
    }
    d.pending.clear();
    if (d.confirm) {
      dbus_message_unref(d.confirm);
      d.confirm = nullptr;
    }
    if (d.conn) {
      dbus_connection_close(d.conn);
      dbus_connection_unref(d.conn);
      d.conn = nullptr;
    }
    d.agent = false;
    d.refreshing = false;
    d.busy.clear();
    d.objects = {};
    set([](BtState& s) { s = BtState{}; });
  };
  const auto open = [&] {
    DBusError error;
    dbus_error_init(&error);
    DBusConnection* conn =
        dbus_connection_open_private(d.address.toUtf8().constData(), &error);
    if (conn && d.bus && !dbus_bus_register(conn, &error)) {
      dbus_connection_close(conn);
      dbus_connection_unref(conn);
      conn = nullptr;
    }
    dbus_error_free(&error);
    if (!conn) return false;
    dbus_connection_set_exit_on_disconnect(conn, FALSE);
    dbus_connection_register_object_path(conn, kAgentPath, &vtable, &context);
    d.conn = conn;
    d.next_refresh = {};
    return true;
  };

  while (!stop.stop_requested()) {
    const auto now = std::chrono::steady_clock::now();
    if (!d.conn) {
      if (now >= d.next_open && !open()) { d.next_open = now + kReopen; }
      if (!d.conn) {
        // Jobs while there is no bus: dropped (State says unavailable).
        std::lock_guard lock{mutex_};
        jobs_.clear();
      }
      if (!d.conn) {
        std::this_thread::sleep_for(std::chrono::milliseconds{100});
        continue;
      }
    }
    if (!dbus_connection_read_write_dispatch(d.conn, 50)) {
      close();  // bus gone
      d.next_open = now + kReopen;
      continue;
    }
    for (std::size_t i = 0; i < d.pending.size();) {
      if (!dbus_pending_call_get_completed(d.pending[i].call)) {
        ++i;
        continue;
      }
      Impl::Pending p = std::move(d.pending[i]);
      d.pending.erase(d.pending.begin() + static_cast<std::ptrdiff_t>(i));
      DBusMessage* reply = dbus_pending_call_steal_reply(p.call);
      dbus_pending_call_unref(p.call);
      p.done(reply);
      if (reply) dbus_message_unref(reply);
    }
    std::deque<std::pair<Job, QString>> jobs;
    {
      std::lock_guard lock{mutex_};
      jobs.swap(jobs_);
    }
    for (const auto& [job, arg] : jobs) {
      switch (job) {
        case Job::kScanOn:
          if (d.objects.adapter.isEmpty()) break;
          set_bool(d.objects.adapter, kAdapter, "Powered", true);
          // Phones share their internet over classic Bluetooth (BR/EDR).
          call(
              d.objects.adapter,
              kAdapter,
              "SetDiscoveryFilter",
              [](DBusMessageIter* it) {
                DBusMessageIter dict, entry, v;
                dbus_message_iter_open_container(
                    it, DBUS_TYPE_ARRAY, "{sv}", &dict);
                dbus_message_iter_open_container(
                    &dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
                const char* k = "Transport";
                const char* val = "bredr";
                dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &k);
                dbus_message_iter_open_container(
                    &entry, DBUS_TYPE_VARIANT, DBUS_TYPE_STRING_AS_STRING, &v);
                dbus_message_iter_append_basic(&v, DBUS_TYPE_STRING, &val);
                dbus_message_iter_close_container(&entry, &v);
                dbus_message_iter_close_container(&dict, &entry);
                dbus_message_iter_close_container(it, &dict);
              },
              kCallTimeoutMs,
              [](DBusMessage*) {});
          call(d.objects.adapter,
               kAdapter,
               "StartDiscovery",
               {},
               kCallTimeoutMs,
               [&, this](DBusMessage* reply) {
                 const QString error = ErrorText(reply);
                 if (!error.isEmpty() &&
                     ErrorName(reply) !=
                         QLatin1String("org.bluez.Error.InProgress")) {
                   set([&](BtState& s) {
                     s.status = QStringLiteral("Can't scan: %1").arg(error);
                   });
                 }
                 d.next_refresh = {};
               });
          break;
        case Job::kScanOff:
          if (d.objects.adapter.isEmpty()) break;
          call(d.objects.adapter,
               kAdapter,
               "StopDiscovery",
               {},
               kCallTimeoutMs,
               [](DBusMessage*) {});
          break;
        case Job::kPair: {
          if (!d.busy.isEmpty()) break;
          d.busy = arg;
          const QString name = name_of(arg);
          set([&](BtState& s) {
            s.status = QStringLiteral("Pairing with %1").arg(name);
          });
          call(arg,
               kDevice,
               "Pair",
               {},
               kPairTimeoutMs,
               [&, this, arg, name](DBusMessage* reply) {
                 const QString error = ErrorText(reply);
                 set([](BtState& s) { s.passkey.reset(); });
                 if (!error.isEmpty() &&
                     ErrorName(reply) !=
                         QLatin1String("org.bluez.Error.AlreadyExists")) {
                   d.busy.clear();
                   set([&](BtState& s) {
                     s.status = QStringLiteral("Not paired: %1").arg(error);
                   });
                   return;
                 }
                 // Trusted: it may reconnect without asking again.
                 set_bool(arg, kDevice, "Trusted", true);
                 d.next_refresh = {};
                 connect_nap(arg);
               });
          break;
        }
        case Job::kConfirm:
        case Job::kReject:
          if (!d.confirm) break;
          {
            DBusMessage* reply =
                job == Job::kConfirm
                    ? dbus_message_new_method_return(d.confirm)
                    : dbus_message_new_error(
                          d.confirm, kRejected, "the numbers differ");
            dbus_connection_send(d.conn, reply, nullptr);
            dbus_message_unref(reply);
            dbus_message_unref(d.confirm);
            d.confirm = nullptr;
            set([](BtState& s) { s.passkey.reset(); });
          }
          break;
        case Job::kConnect: {
          const BtDevice* dev = path_of(arg);
          // Not "paired" from the list: it may be a second old (just paired).
          if (!d.busy.isEmpty() || !dev || dev->online) break;
          connect_nap(dev->path);
          break;
        }
        case Job::kForget: {
          const BtDevice* dev = path_of(arg);
          if (!dev) break;
          const QString path = dev->path;
          const QString name = dev->name;
          call(path,
               kNetwork,
               "Disconnect",
               {},
               kCallTimeoutMs,
               [](DBusMessage*) {});
          call(d.objects.adapter,
               kAdapter,
               "RemoveDevice",
               object_arg(path),
               kCallTimeoutMs,
               [&, this, name](DBusMessage*) {
                 set([&](BtState& s) {
                   s.status = QStringLiteral("Forgot %1").arg(name);
                 });
                 d.next_refresh = {};
               });
          break;
        }
      }
    }
    if (std::chrono::steady_clock::now() >= d.next_refresh) {
      d.next_refresh = std::chrono::steady_clock::now() + kRefresh;
      refresh();
    }
  }
  close();
}

}  // namespace aember::clock
