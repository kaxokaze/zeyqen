#include <iostream>

#include <zeyqen/common/version.h>

int main()
{
    std::cout << "zeyqen-host " << zeyqen::common::kVersion << " ("
              << zeyqen::common::build_info() << ")\n";
    return 0;
}
