/**
 * @file fleet.h
 * @brief The device's standing in the fleet, from aember-auth's socket
 *        (`/run/aember-auth/auth.sock`, bound into the container).
 *
 * aember-auth answers {"op": "status"} with one JSON line:
 * {"ok", "enrolled", "claimed": true|false|null, "claim_code", "device_id",
 * "server"}. An unclaimed device shows its claim code so that an admin can
 * claim it: `aember-fleet claim XXXX-XXXX`.
 */
#pragma once

#include <QByteArray>
#include <QString>
#include <optional>

namespace aember::clock {

struct FleetStatus {
  bool available = false;       ///< aember-auth answered
  std::optional<bool> claimed;  ///< unknown until it reached the server
  QString claim_code;
  QString device_id;
  QString server;
};

/// One status line from aember-auth; anything unreadable: not available.
FleetStatus ParseFleetStatus(const QByteArray& line);

/// The status line from aember-auth's socket at @p path (short timeouts),
/// empty when nobody answers.
QByteArray QueryFleetStatus(const QString& path);

/// This build's version (CMake: the project's or $AEMBER_CLOCK_VERSION).
QString ClockVersion();

/// What the settings row says.
QString FleetSummary(const FleetStatus& status);

}  // namespace aember::clock
