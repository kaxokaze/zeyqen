// M1.4: resource probe classification against harness scenarios.

#include <winsock2.h>
#include <windows.h>

#include <cstdint>
#include <iterator>
#include <string>

#include <zeyqen/download/resource_probe.h>
#include <zeyqen/http/url.h>

#include "test_harness.h"

namespace {

std::string environment(const wchar_t* name)
{
    wchar_t buffer[256] = {};
    const DWORD length = GetEnvironmentVariableW(name, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0 || length >= std::size(buffer)) return {};
    std::string out;
    for (DWORD i = 0; i < length; ++i) out.push_back(static_cast<char>(buffer[i]));
    return out;
}

} // namespace

int main()
{
    const std::string port = environment(L"ZEYQEN_PROBE_PORT");
    const std::string scenario = environment(L"ZEYQEN_PROBE_SCENARIO");
    CHECK(!port.empty());
    CHECK(!scenario.empty());
    if (port.empty() || scenario.empty()) return 1;

    const auto url = zeyqen::http::parse_url("http://127.0.0.1:" + port + "/file");
    CHECK(url.has_value());
    if (!url) return 1;

    const zeyqen::download::ProbeResult result = zeyqen::download::probe(*url);
    CHECK(result.error.empty());
    CHECK(result.status != 0);

    constexpr std::uint64_t kFileSize = 8ull * 1024 * 1024;
    if (scenario == "S01") {
        CHECK(result.classification == zeyqen::download::ProbeClassification::ranged);
        CHECK(result.status == 206);
        CHECK(result.range_supported);
        CHECK(result.total_size_known);
        CHECK(result.total_size == kFileSize);
        CHECK(!result.etag.empty());
        CHECK(!result.last_modified.empty());
    } else if (scenario == "S06") {
        CHECK(result.classification == zeyqen::download::ProbeClassification::whole_file);
        CHECK(result.status == 200);
        CHECK(!result.range_supported);
        CHECK(result.total_size_known);
        CHECK(result.total_size == kFileSize);
    } else if (scenario == "S07") {
        CHECK(result.classification == zeyqen::download::ProbeClassification::range_forbidden);
        CHECK(result.status == 403);
    } else if (scenario == "S08") {
        CHECK(result.classification ==
              zeyqen::download::ProbeClassification::range_not_satisfiable);
        CHECK(result.status == 416);
        CHECK(result.total_size_known);
        CHECK(result.total_size == kFileSize);
    } else {
        CHECK(false);
    }

    return zeyqen::test::failures == 0 ? 0 : 1;
}
