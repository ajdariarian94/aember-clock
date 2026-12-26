/**
 * @file weather.h
 * @brief The weather from Open-Meteo (free, no API key): request and parse.
 */
#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>
#include <optional>

namespace aember::clock {

/// What the sky looks like: one icon each.
enum class Sky {
  kClear,
  kPartlyCloudy,
  kCloudy,
  kFog,
  kDrizzle,
  kRain,
  kSnow,
  kThunder
};

struct Weather {
  double temperature_c = 0;
  double high_c = 0;
  double low_c = 0;
  int code = 0;  ///< WMO weather code
  bool is_day = true;
  int utc_offset_s = 0;  ///< the place's offset from UTC (DST included)
  QString timezone;      ///< e.g. "Europe/Berlin"
};

/// The forecast request for @p latitude / @p longitude: current
/// temperature and code, today's high and low, the local UTC offset.
/// Plain HTTP: the SDK's Qt has no TLS backend (an open item).
QUrl WeatherUrl(double latitude, double longitude, bool https = false);

/// Whether Qt can do HTTPS here: its SDK built with OpenSSL, the TLS
/// plugin and libssl in the container. Otherwise the weather is plain HTTP.
bool TlsAvailable();

/// Parses Open-Meteo's answer. Missing optional fields keep their
/// defaults; no "current" temperature or code: nullopt. Never throws.
std::optional<Weather> ParseWeather(const QByteArray& json);

Sky SkyFromCode(int wmo_code);

/// A short English description of @p wmo_code ("Light rain").
QString Describe(int wmo_code);

}  // namespace aember::clock
