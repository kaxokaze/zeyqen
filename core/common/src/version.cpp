#include <zeyqen/common/build_info.h>
#include <zeyqen/common/version.h>

namespace zeyqen::common {

std::string_view version_string() noexcept
{
    return "ZEYQEN 0.1.0";
}

std::string_view build_info() noexcept
{
    return "0.1.0+" ZEYQEN_BUILD_COMMIT " " ZEYQEN_BUILD_CONFIG " " ZEYQEN_BUILD_COMPILER;
}

} // namespace zeyqen::common
