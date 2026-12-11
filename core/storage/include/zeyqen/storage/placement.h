#pragma once

#include <windows.h>

#include <string>

namespace zeyqen::storage {

struct PlacementResult {
    std::wstring final_path;
};

// "archive.tar.gz" with index 2 -> "archive.tar (2).gz"
[[nodiscard]] std::wstring numbered_basename(const std::wstring& name, unsigned index);

// No-replace, write-through move to one exact path. Fails with
// ERROR_ALREADY_EXISTS rather than replacing anything.
[[nodiscard]] DWORD place_exact(const std::wstring& staging_path,
                               const std::wstring& final_path) noexcept;

// Moves the staging file into `directory`, choosing a free name derived from
// `preferred_name`. Never replaces an existing file: collisions become
// "stem (N).ext". The staging file must be on the same volume as the
// destination. MOVEFILE_WRITE_THROUGH makes the rename durable before return.
//
// Returns ERROR_SUCCESS or the Win32 error that stopped placement.
[[nodiscard]] DWORD place_no_overwrite(const std::wstring& staging_path,
                                      const std::wstring& directory,
                                      const std::wstring& preferred_name,
                                      PlacementResult& result) noexcept;

} // namespace zeyqen::storage
