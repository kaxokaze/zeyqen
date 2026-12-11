#pragma once

#include <cstdint>
#include <string>

#include <zeyqen/http/url.h>

namespace zeyqen::download {

enum class ProbeClassification {
    ranged,
    whole_file,
    range_forbidden,
    range_not_satisfiable,
    redirect,
    http_error,
    network_error,
};

struct ProbeOptions {
    std::string user_agent = "ZEYQEN/0.1.0";
};

struct ProbeResult {
    ProbeClassification classification = ProbeClassification::network_error;
    int status = 0;
    bool range_supported = false;
    bool total_size_known = false;
    std::uint64_t total_size = 0;
    std::string content_type;
    std::string etag;
    std::string last_modified;
    std::string location;
    std::string final_url;
    std::string error;

    [[nodiscard]] bool ok() const noexcept
    {
        return classification == ProbeClassification::ranged ||
               classification == ProbeClassification::whole_file;
    }
};

// Sends one ranged GET (Range: bytes=0-1023) and classifies the response.
// Synchronous for now: the engine's control executor will own dispatch later.
[[nodiscard]] ProbeResult probe(const http::Url& url, const ProbeOptions& options = {});

} // namespace zeyqen::download
