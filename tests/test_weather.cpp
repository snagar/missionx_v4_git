// =====================================================================================
// tests/test_weather.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 69: the internet METAR's request URL and how its answer is read. No network is
//   used here (the request itself is tried in the app).
// =====================================================================================

#include <doctest/doctest.h>

#include "core/weather/metar_area.hpp"
#include "core/weather/metar_service.hpp"

using namespace mx::weather;

TEST_CASE("weather: METAR URL and answer (build 69)")
{
  CHECK(metar_url_cai("kpdx") == "https://aviationweather.gov/api/data/metar?format=raw&ids=KPDX");
  CHECK(metar_url_cai(" K-SEA ") == "https://aviationweather.gov/api/data/metar?format=raw&ids=KSEA");   // only letters and digits

  CHECK(metar_from_reply_cai("METAR KPDX 241053Z 13006KT 10SM FEW040 06/03 A3012\n") == "METAR KPDX 241053Z 13006KT 10SM FEW040 06/03 A3012");
  CHECK(metar_from_reply_cai("\r\n  KSEA 241053Z 00000KT 10SM CLR 02/M01 A3020  \r\n") == "KSEA 241053Z 00000KT 10SM CLR 02/M01 A3020");
  CHECK(metar_from_reply_cai("").empty());          // no METAR for that airport
  CHECK(metar_from_reply_cai("\n\n").empty());
  CHECK(metar_from_reply_cai("<html><body>error</body></html>").empty());   // not a METAR

  metar_service_cai svc;
  CHECK(!svc.get_cai("KPDX").has_value());   // never asked
}

TEST_CASE("http: the host for quiet log lines (build 69 fix4)")
{
  using mx::util::http_host_cai;
  CHECK(http_host_cai("https://aviationweather.gov/api/data/metar?ids=KPDX") == "aviationweather.gov");
  CHECK(http_host_cai("https://example.com:8443?code=SECRET") == "example.com:8443");
  CHECK(http_host_cai("example.com/path") == "example.com");
}

TEST_CASE("http: request defaults and when a retry is worth it (build 70)")
{
  using namespace mx::util;
  http_request request;
  CHECK(!request.post_body.has_value());   // GET unless a body is set
  CHECK(request.verify_tls);
  CHECK(request.tries == 1);
  CHECK(request.log_mode == http_log::full);
  request.post_body = "";
  CHECK(request.post_body.has_value());    // an empty POST is still a POST

  http_result answer;
  answer.status = 503;
  CHECK(http_retry_worth_cai(answer, 0));     // 5xx: try again
  answer.status = 404;
  CHECK(!http_retry_worth_cai(answer, 0));    // 4xx: no
  answer.status = 0;
  CHECK(http_retry_worth_cai(answer, 7));     // CURLE_COULDNT_CONNECT
  CHECK(http_retry_worth_cai(answer, 28));    // CURLE_OPERATION_TIMEDOUT
  CHECK(!http_retry_worth_cai(answer, 60));   // a certificate problem: no
}

TEST_CASE("weather: the stations' METARs of an area (build 73)")
{
  using namespace mx::weather;
  area_box box{ 45.0, 46.0, -123.0, -122.0 };
  CHECK(metar_area_url_cai(box) == "https://aviationweather.gov/api/data/metar?format=json&bbox=45.000,-123.000,46.000,-122.000");

  const std::string json = R"([
    {"icaoId":"KPDX","lat":45.5958,"lon":-122.6093,"rawOb":"METAR KPDX 241453Z 13008G18KT 10SM FEW010 BKN025 06/03 A3012","fltCat":"MVFR","wdir":130,"wspd":8,"wgst":18,"visib":"10+","clouds":[{"cover":"FEW","base":1000},{"cover":"BKN","base":2500}]},
    {"icaoId":"KTTD","lat":45.5494,"lon":-122.4013,"rawOb":"METAR KTTD 241453Z VRB03KT 10SM CLR 05/02 A3013","fltCat":"VFR","wdir":"VRB","wspd":3},
    {"icaoId":"","lat":1,"lon":2},
    {"icaoId":"BAD1"}
  ])";
  std::string error;
  const auto  stations = parse_metar_area_cai(json, error);
  CHECK(error.empty());
  REQUIRE(stations.size() == 2);
  CHECK(stations[0].icao == "KPDX");
  CHECK(stations[0].flight_category == "MVFR");
  REQUIRE(stations[0].wind_dir_deg.has_value());
  CHECK(*stations[0].wind_dir_deg == 130);
  CHECK(stations[0].wind_kt == 8);
  REQUIRE(stations[0].gust_kt.has_value());
  CHECK(*stations[0].gust_kt == 18);
  CHECK(stations[0].ceiling == "BKN025");   // the lowest BKN / OVC, not the FEW under it
  CHECK(stations[0].visibility == "10+");
  CHECK(!stations[1].wind_dir_deg.has_value());   // variable
  CHECK(stations[1].wind_variable);
  CHECK(stations[1].ceiling.empty());
  CHECK(!stations[1].gust_kt.has_value());

  CHECK(parse_metar_area_cai("", error).empty());   // no station
  CHECK(error.empty());
  CHECK(parse_metar_area_cai("<html>error</html>", error).empty());
  CHECK(!error.empty());
}

TEST_CASE("http: while stopping, no request starts and no retry (build 75)")
{
  using namespace mx::util;
  set_http_stopping_cai(true);
  CHECK(http_stopping_cai());
  const auto answer = http_get_cai("https://example.invalid/");
  CHECK(!answer.ok);
  CHECK(answer.error == "Mission-X is stopping");
  http_result server_error;
  server_error.status = 503;
  CHECK(!http_retry_worth_cai(server_error, 0));   // no new try while stopping
  set_http_stopping_cai(false);
  CHECK(!http_stopping_cai());
  CHECK(http_retry_worth_cai(server_error, 0));
}

// build 97: the nearest station with a METAR (an airport without one)
TEST_CASE("weather: the nearest station with a METAR (build 97)")
{
  std::vector<mx::weather::station_metar> stations;
  mx::weather::station_metar near_one;
  near_one.icao = "KDLS";
  near_one.lat  = 45.62;
  near_one.lon  = -121.17;
  near_one.raw  = "KDLS 262353Z 27010KT 10SM CLR";
  mx::weather::station_metar empty = near_one;
  empty.icao = "KXXX";
  empty.lat  = 46.0;
  empty.lon  = -121.52;
  empty.raw.clear();   // no METAR text: never picked
  mx::weather::station_metar far_one = near_one;
  far_one.icao = "KSEA";
  far_one.lat  = 47.45;
  far_one.lon  = -122.31;
  stations     = { empty, far_one, near_one };
  const auto nearest = mx::weather::nearest_station_cai(stations, 46.0, -121.524, "66WA");
  REQUIRE(nearest.has_value());
  CHECK(nearest->station.icao == "KDLS");
  CHECK(nearest->distance_nm == doctest::Approx(27.2).epsilon(0.02));
  CHECK_FALSE(mx::weather::nearest_station_cai(stations, 46.0, -121.524, "66WA", 10.0).has_value());
  CHECK_FALSE(mx::weather::nearest_station_cai({ near_one }, 45.62, -121.17, "KDLS").has_value());   // the airport itself is skipped
}
