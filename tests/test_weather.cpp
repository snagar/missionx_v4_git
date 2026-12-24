// =====================================================================================
// tests/test_weather.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 69: the internet METAR's request URL and how its answer is read. No network is
//   used here (the request itself is tried in the app).
// =====================================================================================

#include <doctest/doctest.h>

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
