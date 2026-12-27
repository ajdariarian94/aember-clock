/**
 * @file fleet.cpp
 * @brief aember-auth's status (see fleet.h).
 */
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>

#include <aember-clock/fleet.h>

namespace aember::clock {

FleetStatus ParseFleetStatus(const QByteArray& line) {
  FleetStatus s;
  const QJsonDocument doc = QJsonDocument::fromJson(line.trimmed());
  if (!doc.isObject()) return s;
  const QJsonObject o = doc.object();
  if (o.value(QStringLiteral("ok")).toBool() != true) return s;
  s.available = true;
  const auto claimed = o.value(QStringLiteral("claimed"));
  if (claimed.isBool()) s.claimed = claimed.toBool();
  s.claim_code = o.value(QStringLiteral("claim_code")).toString();
  s.device_id = o.value(QStringLiteral("device_id")).toString();
  s.server = o.value(QStringLiteral("server")).toString();
  return s;
}

QByteArray QueryFleetStatus(const QString& path) {
  QLocalSocket socket;
  socket.connectToServer(path);
  if (!socket.waitForConnected(200)) return {};
  socket.write(R"({"op":"status"})"
               "\n");
  if (!socket.waitForBytesWritten(200)) return {};
  QByteArray line;
  while (!line.contains('\n') && socket.waitForReadyRead(500)) {
    line += socket.readAll();
    if (line.size() > 4096) return {};
  }
  return line;
}

QString ClockVersion() {
  return QStringLiteral(AEMBER_CLOCK_VERSION);
}

QString FleetSummary(const FleetStatus& s) {
  if (!s.available) return QStringLiteral("Not set up");
  if (s.claimed == true) return QStringLiteral("Claimed");
  if (!s.claim_code.isEmpty())
    return QStringLiteral("Code %1").arg(s.claim_code);
  return QStringLiteral("Connecting");
}

}  // namespace aember::clock
