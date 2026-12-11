#include <string_view>

#include <zeyqen/common/version.h>

#include "test_harness.h"

int main()
{
    using zeyqen::common::build_info;
    using zeyqen::common::kVersion;
    using zeyqen::common::version_string;

    CHECK(!kVersion.empty());
    CHECK(!version_string().empty());
    CHECK(version_string().find("ZEYQEN") != std::string_view::npos);
    CHECK(version_string().find(kVersion) != std::string_view::npos);
    CHECK(!build_info().empty());
    CHECK(build_info().find('+') != std::string_view::npos);

    return zeyqen::test::failures == 0 ? 0 : 1;
}
