/**
 * @file weather.cpp
 * @brief Open-Meteo request and parser (see weather.h).
 */
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrlQuery>

#include <QtNetwork/qtnetworkglobal.h>
#if QT_CONFIG(ssl)
#include <QSslSocket>
#endif

#include <aember-clock/weather.h>

namespace aember::clock {

bool TlsAvailable() {
#if QT_CONFIG(ssl)
  return QSslSocket::supportsSsl();
#else
  return false;
#endif
}

QUrl WeatherUrl(double latitude, double longitude, bool https) {
  QUrl url{QStringLiteral("http://api.open-meteo.com/v1/forecast")};
  if (https) url.setScheme(QStringLiteral("https"));
  QUrlQuery q;
  q.addQueryItem(QStringLiteral("latitude"), QString::number(latitude, 'f', 4));
  q.addQueryItem(QStringLiteral("longitude"),
                 QString::number(longitude, 'f', 4));
  q.addQueryItem(QStringLiteral("current"),
                 QStringLiteral("temperature_2m,weather_code,is_day"));
  q.addQueryItem(QStringLiteral("daily"),
                 QStringLiteral("temperature_2m_max,temperature_2m_min"));
  q.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
  q.addQueryItem(QStringLiteral("forecast_days"), QStringLiteral("1"));
  url.setQuery(q);
  return url;
}

std::optional<Weather> ParseWeather(const QByteArray& json) {
  QJsonParseError error{};
  const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
  if (error.error != QJsonParseError::NoError || !doc.isObject()) return {};
  const QJsonObject root = doc.object();
  const QJsonObject current = root.value(QLatin1String("current")).toObject();
  const QJsonValue temperature = current.value(QLatin1String("temperature_2m"));
  const QJsonValue code = current.value(QLatin1String("weather_code"));
  if (!temperature.isDouble() || !code.isDouble()) return {};

  Weather w;
  w.temperature_c = temperature.toDouble();
  w.code = code.toInt();
  w.is_day = current.value(QLatin1String("is_day")).toInt(1) != 0;
  // Offsets beyond +-18 h are not real places: keep UTC.
  const int offset = root.value(QLatin1String("utc_offset_seconds")).toInt(0);
  w.utc_offset_s = (offset >= -18 * 3600 && offset <= 18 * 3600) ? offset : 0;
  w.timezone = root.value(QLatin1String("timezone")).toString();

  const QJsonObject daily = root.value(QLatin1String("daily")).toObject();
  const QJsonValue high =
      daily.value(QLatin1String("temperature_2m_max")).toArray().at(0);
  const QJsonValue low =
      daily.value(QLatin1String("temperature_2m_min")).toArray().at(0);
  w.high_c = high.isDouble() ? high.toDouble() : w.temperature_c;
  w.low_c = low.isDouble() ? low.toDouble() : w.temperature_c;
  return w;
}

Sky SkyFromCode(int c) {
  // WMO codes as Open-Meteo documents them.
  if (c == 0) return Sky::kClear;
  if (c == 1 || c == 2) return Sky::kPartlyCloudy;
  if (c == 3) return Sky::kCloudy;
  if (c == 45 || c == 48) return Sky::kFog;
  if (c >= 51 && c <= 57) return Sky::kDrizzle;
  if ((c >= 61 && c <= 67) || (c >= 80 && c <= 82)) return Sky::kRain;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return Sky::kSnow;
  if (c >= 95 && c <= 99) return Sky::kThunder;
  return Sky::kCloudy;
}

QString Describe(int c) {
  switch (c) {
    case 0:
      return QStringLiteral("Clear sky");
    case 1:
      return QStringLiteral("Mainly clear");
    case 2:
      return QStringLiteral("Partly cloudy");
    case 3:
      return QStringLiteral("Overcast");
    case 45:
    case 48:
      return QStringLiteral("Fog");
    case 51:
    case 53:
    case 55:
      return QStringLiteral("Drizzle");
    case 56:
    case 57:
      return QStringLiteral("Freezing drizzle");
    case 61:
      return QStringLiteral("Light rain");
    case 63:
      return QStringLiteral("Rain");
    case 65:
      return QStringLiteral("Heavy rain");
    case 66:
    case 67:
      return QStringLiteral("Freezing rain");
    case 71:
      return QStringLiteral("Light snow");
    case 73:
      return QStringLiteral("Snow");
    case 75:
      return QStringLiteral("Heavy snow");
    case 77:
      return QStringLiteral("Snow grains");
    case 80:
    case 81:
    case 82:
      return QStringLiteral("Rain showers");
    case 85:
    case 86:
      return QStringLiteral("Snow showers");
    case 95:
      return QStringLiteral("Thunderstorm");
    case 96:
    case 99:
      return QStringLiteral("Thunderstorm, hail");
    default:
      return QStringLiteral("Weather %1").arg(c);
  }
}

}  // namespace aember::clock
