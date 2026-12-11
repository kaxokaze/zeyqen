#include <iostream>

#include <zeyqen/common/version.h>

int main()
{
    std::cout << zeyqen::common::version_string() << " (" << zeyqen::common::build_info() << ")\n";
    return 0;
}
