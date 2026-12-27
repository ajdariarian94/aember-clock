// A fake bluetoothd for BluezClient's tests: a D-Bus peer server (no
// dbus-daemon) with one adapter and one phone that offers its internet.
// Pairing asks the client's agent for numeric comparison, like BlueZ.
#pragma once

#include <QString>
#include <QStringList>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include <dbus/dbus.h>
#include <poll.h>

namespace aember::clock::test {

class FakeBluez {
 public:
  static constexpr const char* kAdapterPath = "/org/bluez/hci0";
  static constexpr const char* kPhonePath =
      "/org/bluez/hci0/dev_11_22_33_44_55_66";
  static constexpr const char* kPhoneAddress = "11:22:33:44:55:66";
  static constexpr dbus_uint32_t kPasskey = 42917;

  struct World {
    bool powered = false;
    bool discovering = false;
    std::string transport;  // SetDiscoveryFilter's
    bool paired = false;
    bool trusted = false;
    bool online = false;
    bool agent = false;
    bool tethering = true;  // the phone shares its internet
  };

  FakeBluez() {
    DBusError error;
    dbus_error_init(&error);
    server_ = dbus_server_listen("unix:tmpdir=/tmp", &error);
    dbus_error_free(&error);
    if (!server_) return;
    char* address = dbus_server_get_address(server_);
    address_ = QString::fromUtf8(address);
    dbus_free(address);
    dbus_server_set_watch_functions(server_,
                                    &FakeBluez::AddWatch,
                                    &FakeBluez::RemoveWatch,
                                    &FakeBluez::ToggleWatch,
                                    this,
                                    nullptr);
    dbus_server_set_new_connection_function(
        server_, &FakeBluez::NewConnection, this, nullptr);
    thread_ = std::thread{[this] { Loop(); }};
  }

  ~FakeBluez() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
    for (DBusConnection* c : connections_) {
      dbus_connection_close(c);
      dbus_connection_unref(c);
    }
    if (server_) {
      dbus_server_disconnect(server_);
      dbus_server_unref(server_);
    }
  }

  [[nodiscard]] QString address() const { return address_; }

  [[nodiscard]] World world() {
    std::lock_guard lock{mutex_};
    return world_;
  }
  void SetTethering(bool on) {
    std::lock_guard lock{mutex_};
    world_.tethering = on;
  }

 private:
  using Value = std::variant<bool, std::string, dbus_int16_t, QStringList>;
  using Props = std::vector<std::pair<std::string, Value>>;
  using Objects = std::map<std::string, std::map<std::string, Props>>;

  static dbus_bool_t AddWatch(DBusWatch* w, void* data) {
    static_cast<FakeBluez*>(data)->watches_.push_back(w);
    return TRUE;
  }
  static void RemoveWatch(DBusWatch* w, void* data) {
    auto& ws = static_cast<FakeBluez*>(data)->watches_;
    std::erase(ws, w);
  }
  static void ToggleWatch(DBusWatch*, void*) {}

  static void NewConnection(DBusServer*, DBusConnection* conn, void* data) {
    auto* self = static_cast<FakeBluez*>(data);
    dbus_connection_ref(conn);
    dbus_connection_add_filter(conn, &FakeBluez::Filter, self, nullptr);
    self->connections_.push_back(conn);
  }

  void Loop() {
    while (!stop_) {
      std::vector<pollfd> fds;
      std::vector<DBusWatch*> ws;
      for (DBusWatch* w : watches_) {
        if (!dbus_watch_get_enabled(w)) continue;
        const unsigned flags = dbus_watch_get_flags(w);
        short events = 0;
        if (flags & DBUS_WATCH_READABLE) events |= POLLIN;
        if (flags & DBUS_WATCH_WRITABLE) events |= POLLOUT;
        fds.push_back({dbus_watch_get_unix_fd(w), events, 0});
        ws.push_back(w);
      }
      ::poll(fds.data(), fds.size(), 10);
      for (std::size_t i = 0; i < fds.size(); ++i) {
        unsigned flags = 0;
        if (fds[i].revents & POLLIN) flags |= DBUS_WATCH_READABLE;
        if (fds[i].revents & POLLOUT) flags |= DBUS_WATCH_WRITABLE;
        if (fds[i].revents & POLLHUP) flags |= DBUS_WATCH_HANGUP;
        if (flags) dbus_watch_handle(ws[i], flags);
      }
      for (DBusConnection* c : connections_) {
        dbus_connection_read_write_dispatch(c, 0);
      }
      FinishPairing();
    }
  }

  // The agent's answer to RequestConfirmation decides the pairing.
  void FinishPairing() {
    if (!confirm_ || !dbus_pending_call_get_completed(confirm_)) return;
    DBusMessage* answer = dbus_pending_call_steal_reply(confirm_);
    dbus_pending_call_unref(confirm_);
    confirm_ = nullptr;
    const bool yes = answer && dbus_message_get_type(answer) ==
                                   DBUS_MESSAGE_TYPE_METHOD_RETURN;
    if (answer) dbus_message_unref(answer);
    DBusMessage* reply =
        yes ? dbus_message_new_method_return(pair_)
            : dbus_message_new_error(pair_,
                                     "org.bluez.Error.AuthenticationRejected",
                                     "Authentication Rejected");
    {
      std::lock_guard lock{mutex_};
      world_.paired = yes;
    }
    dbus_connection_send(pair_conn_, reply, nullptr);
    dbus_message_unref(reply);
    dbus_message_unref(pair_);
    pair_ = nullptr;
  }

  static void AppendValue(DBusMessageIter* it, const Value& value) {
    DBusMessageIter v;
    if (const bool* b = std::get_if<bool>(&value)) {
      dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "b", &v);
      dbus_bool_t x = *b ? TRUE : FALSE;
      dbus_message_iter_append_basic(&v, DBUS_TYPE_BOOLEAN, &x);
    } else if (const auto* s = std::get_if<std::string>(&value)) {
      dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "s", &v);
      const char* x = s->c_str();
      dbus_message_iter_append_basic(&v, DBUS_TYPE_STRING, &x);
    } else if (const auto* n = std::get_if<dbus_int16_t>(&value)) {
      dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "n", &v);
      dbus_message_iter_append_basic(&v, DBUS_TYPE_INT16, n);
    } else {
      dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "as", &v);
      DBusMessageIter a;
      dbus_message_iter_open_container(&v, DBUS_TYPE_ARRAY, "s", &a);
      for (const QString& s : std::get<QStringList>(value)) {
        const QByteArray bytes = s.toUtf8();
        const char* x = bytes.constData();
        dbus_message_iter_append_basic(&a, DBUS_TYPE_STRING, &x);
      }
      dbus_message_iter_close_container(&v, &a);
    }
    dbus_message_iter_close_container(it, &v);
  }

  Objects Tree() {
    std::lock_guard lock{mutex_};
    const World& w = world_;
    Objects o;
    o["/org/bluez"]["org.bluez.AgentManager1"] = {};
    o[kAdapterPath]["org.bluez.Adapter1"] = {
        {"Address", std::string{"AA:AA:AA:AA:AA:AA"}},
        {"Powered", w.powered},
        {"Discovering", w.discovering}};
    if (w.discovering || w.paired) {
      Props phone{
          {"Address", std::string{kPhoneAddress}},
          {"Name", std::string{"Pixel 8"}},
          {"Alias", std::string{"Pixel 8"}},
          {"Icon", std::string{"phone"}},
          {"Paired", w.paired},
          {"Trusted", w.trusted},
          {"Connected", w.online},
          {"UUIDs",
           QStringList{
               QStringLiteral("0000110a-0000-1000-8000-00805f9b34fb"),
               QStringLiteral("00001116-0000-1000-8000-00805f9b34fb")}}};
      if (w.discovering) phone.emplace_back("RSSI", dbus_int16_t{-48});
      o[kPhonePath]["org.bluez.Device1"] = phone;
      Props net{{"Connected", w.online}, {"UUID", std::string{"nap"}}};
      if (w.online) net.emplace_back("Interface", std::string{"bnep0"});
      o[kPhonePath]["org.bluez.Network1"] = net;
    }
    if (w.discovering) {  // a nameless gadget: not listed
      o["/org/bluez/hci0/dev_77_88_99_AA_BB_CC"]["org.bluez.Device1"] = {
          {"Address", std::string{"77:88:99:AA:BB:CC"}},
          {"Alias", std::string{"77-88-99-AA-BB-CC"}},
          {"Paired", false}};
    }
    return o;
  }

  DBusMessage* ManagedObjects(DBusMessage* call) {
    DBusMessage* reply = dbus_message_new_method_return(call);
    DBusMessageIter it, objects;
    dbus_message_iter_init_append(reply, &it);
    dbus_message_iter_open_container(
        &it, DBUS_TYPE_ARRAY, "{oa{sa{sv}}}", &objects);
    for (const auto& [path, ifaces] : Tree()) {
      DBusMessageIter entry, ia;
      dbus_message_iter_open_container(
          &objects, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
      const char* p = path.c_str();
      dbus_message_iter_append_basic(&entry, DBUS_TYPE_OBJECT_PATH, &p);
      dbus_message_iter_open_container(
          &entry, DBUS_TYPE_ARRAY, "{sa{sv}}", &ia);
      for (const auto& [iface, props] : ifaces) {
        DBusMessageIter ie, pa;
        dbus_message_iter_open_container(
            &ia, DBUS_TYPE_DICT_ENTRY, nullptr, &ie);
        const char* i = iface.c_str();
        dbus_message_iter_append_basic(&ie, DBUS_TYPE_STRING, &i);
        dbus_message_iter_open_container(&ie, DBUS_TYPE_ARRAY, "{sv}", &pa);
        for (const auto& [name, value] : props) {
          DBusMessageIter pe;
          dbus_message_iter_open_container(
              &pa, DBUS_TYPE_DICT_ENTRY, nullptr, &pe);
          const char* n = name.c_str();
          dbus_message_iter_append_basic(&pe, DBUS_TYPE_STRING, &n);
          AppendValue(&pe, value);
          dbus_message_iter_close_container(&pa, &pe);
        }
        dbus_message_iter_close_container(&ie, &pa);
        dbus_message_iter_close_container(&ia, &ie);
      }
      dbus_message_iter_close_container(&entry, &ia);
      dbus_message_iter_close_container(&objects, &entry);
    }
    dbus_message_iter_close_container(&it, &objects);
    return reply;
  }

  static DBusHandlerResult Filter(DBusConnection* conn, DBusMessage* msg,
                                  void* data) {
    auto* self = static_cast<FakeBluez*>(data);
    if (dbus_message_get_type(msg) != DBUS_MESSAGE_TYPE_METHOD_CALL) {
      return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }
    const std::string iface =
        dbus_message_get_interface(msg) ? dbus_message_get_interface(msg) : "";
    const std::string member = dbus_message_get_member(msg);
    const std::string path = dbus_message_get_path(msg);
    DBusMessage* reply = nullptr;
    const auto ok = [&] { reply = dbus_message_new_method_return(msg); };
    World& w = self->world_;

    if (member == "GetManagedObjects") {
      reply = self->ManagedObjects(msg);
    } else if (member == "RegisterAgent") {
      const char* agent = nullptr;
      const char* capability = nullptr;
      dbus_message_get_args(msg,
                            nullptr,
                            DBUS_TYPE_OBJECT_PATH,
                            &agent,
                            DBUS_TYPE_STRING,
                            &capability,
                            DBUS_TYPE_INVALID);
      std::lock_guard lock{self->mutex_};
      self->agent_ = agent ? agent : "";
      w.agent = std::string{capability ? capability : ""} == "DisplayYesNo";
      ok();
    } else if (member == "RequestDefaultAgent") {
      ok();
    } else if (iface == "org.freedesktop.DBus.Properties" && member == "Set") {
      DBusMessageIter it, v;
      dbus_message_iter_init(msg, &it);
      const char* i = nullptr;
      const char* prop = nullptr;
      dbus_message_iter_get_basic(&it, &i);
      dbus_message_iter_next(&it);
      dbus_message_iter_get_basic(&it, &prop);
      dbus_message_iter_next(&it);
      dbus_message_iter_recurse(&it, &v);
      dbus_bool_t b = FALSE;
      dbus_message_iter_get_basic(&v, &b);
      std::lock_guard lock{self->mutex_};
      if (std::string{prop} == "Powered") w.powered = b;
      if (std::string{prop} == "Trusted") w.trusted = b;
      ok();
    } else if (member == "SetDiscoveryFilter") {
      DBusMessageIter it, dict, entry, v;
      dbus_message_iter_init(msg, &it);
      dbus_message_iter_recurse(&it, &dict);
      dbus_message_iter_recurse(&dict, &entry);
      dbus_message_iter_next(&entry);
      dbus_message_iter_recurse(&entry, &v);
      const char* t = nullptr;
      dbus_message_iter_get_basic(&v, &t);
      std::lock_guard lock{self->mutex_};
      w.transport = t ? t : "";
      ok();
    } else if (member == "StartDiscovery" || member == "StopDiscovery") {
      std::lock_guard lock{self->mutex_};
      if (!w.powered) {
        reply = dbus_message_new_error(
            msg, "org.bluez.Error.NotReady", "Resource Not Ready");
      } else {
        w.discovering = member == "StartDiscovery";
        ok();
      }
    } else if (member == "Pair" && path == kPhonePath) {
      // Ask the agent; answer Pair when it has answered.
      DBusMessage* ask = dbus_message_new_method_call(nullptr,
                                                      self->agent_.c_str(),
                                                      "org.bluez.Agent1",
                                                      "RequestConfirmation");
      const char* device = kPhonePath;
      dbus_uint32_t passkey = kPasskey;
      dbus_message_append_args(ask,
                               DBUS_TYPE_OBJECT_PATH,
                               &device,
                               DBUS_TYPE_UINT32,
                               &passkey,
                               DBUS_TYPE_INVALID);
      dbus_connection_send_with_reply(conn, ask, &self->confirm_, 30000);
      dbus_message_unref(ask);
      self->pair_ = dbus_message_ref(msg);
      self->pair_conn_ = conn;
      return DBUS_HANDLER_RESULT_HANDLED;
    } else if (iface == "org.bluez.Network1" && member == "Connect") {
      std::lock_guard lock{self->mutex_};
      if (!w.paired || !w.tethering) {
        reply = dbus_message_new_error(
            msg, "org.bluez.Error.Failed", "Input/output error");
      } else {
        w.online = true;
        reply = dbus_message_new_method_return(msg);
        const char* name = "bnep0";
        dbus_message_append_args(
            reply, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
      }
    } else if (iface == "org.bluez.Network1" && member == "Disconnect") {
      std::lock_guard lock{self->mutex_};
      w.online = false;
      ok();
    } else if (member == "RemoveDevice") {
      std::lock_guard lock{self->mutex_};
      w.paired = w.trusted = w.online = false;
      ok();
    } else {
      reply = dbus_message_new_error(
          msg, DBUS_ERROR_UNKNOWN_METHOD, member.c_str());
    }
    dbus_connection_send(conn, reply, nullptr);
    dbus_message_unref(reply);
    return DBUS_HANDLER_RESULT_HANDLED;
  }

  DBusServer* server_ = nullptr;
  QString address_;
  std::vector<DBusWatch*> watches_;
  std::vector<DBusConnection*> connections_;
  std::thread thread_;
  std::atomic<bool> stop_{false};
  std::mutex mutex_;
  World world_;
  std::string agent_;
  DBusPendingCall* confirm_ = nullptr;
  DBusMessage* pair_ = nullptr;
  DBusConnection* pair_conn_ = nullptr;
};

}  // namespace aember::clock::test
