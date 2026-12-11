// Filename derivation and sanitisation: the boundary between a remote URL and
// the local filesystem.

#include <string>

#include <zeyqen/download/filename.h>

#include "test_harness.h"

int main()
{
    using zeyqen::download::basename_from_target;
    using zeyqen::download::sanitize_filename;

    CHECK(basename_from_target("/a/b/file.zip") == "file.zip");
    CHECK(basename_from_target("/a/b/file.zip?token=1") == "file.zip");
    CHECK(basename_from_target("/a/b/file.zip#frag") == "file.zip");
    CHECK(basename_from_target("/dir/") == "dir");
    CHECK(basename_from_target("/") == "");
    CHECK(basename_from_target("") == "");

    CHECK(sanitize_filename("file.bin") == "file.bin");
    // Path traversal can never survive sanitisation.
    CHECK(sanitize_filename("../../etc/passwd").find('/') == std::string::npos);
    CHECK(sanitize_filename("../../etc/passwd").find('\\') == std::string::npos);
    CHECK(sanitize_filename("..\\..\\windows\\system32").find('\\') == std::string::npos);
    // Reserved device names fall back.
    CHECK(sanitize_filename("CON") == "download.bin");
    CHECK(sanitize_filename("con.txt") == "download.bin");
    CHECK(sanitize_filename("NUL").find("NUL") == std::string::npos);
    // Reserved characters are replaced.
    CHECK(sanitize_filename("a:b?c*d|e").find(':') == std::string::npos);
    CHECK(sanitize_filename("a:b?c*d|e").find('?') == std::string::npos);
    // Trailing dots and spaces are stripped.
    CHECK(sanitize_filename("name...") == "name");
    CHECK(sanitize_filename("name   ") == "name");
    // Empty and dot names fall back.
    CHECK(sanitize_filename("") == "download.bin");
    CHECK(sanitize_filename(".") == "download.bin");
    CHECK(sanitize_filename("..") == "download.bin");
    // Control characters are dropped.
    CHECK(sanitize_filename(std::string("a\0b", 3)).find('\0') == std::string::npos);
    // Length is bounded.
    CHECK(sanitize_filename(std::string(400, 'x')).size() == 255);
    // A custom fallback is honoured.
    CHECK(sanitize_filename("", "file") == "file");

    return zeyqen::test::failures == 0 ? 0 : 1;
}
