#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <zeyqen/download/state_paths.h>

namespace zeyqen::download {

enum class JobState {
    queued,
    probing,
    running,
    paused,
    verifying,
    placing,
    completed,
    failed,
    cancelled,
};

[[nodiscard]] const char* to_string(JobState state) noexcept;

struct JobOptions {
    std::string url;
    std::wstring destination_directory;
    std::string preferred_name;
    std::uint32_t connections = 0; // 0 = automatic (8)
    std::uint64_t speed_limit = 0; // bytes/s, 0 = unlimited
};

struct JobStatus {
    JobState state = JobState::queued;
    std::string message;
    std::uint64_t downloaded = 0;
    std::uint64_t total = 0;
    std::uint32_t streams = 0;
    std::uint64_t bytes_per_second = 0;
    std::string final_path;
};

struct JobControl {
    std::atomic<bool> pause{false};
    std::atomic<bool> cancel{false};
};

using StatusObserver = std::function<void(const JobStatus&)>;

struct DownloadSummary {
    DownloadId id{};
    JobState state = JobState::queued;
    std::string url;
    std::string basename;
    std::wstring destination;
    std::uint64_t downloaded = 0;
    std::uint64_t total = 0;
    std::string final_path;
};

// Creates durable state and runs the download in the foreground.
// Returns ERROR_SUCCESS on completion, ERROR_REQUEST_ABORTED when paused
// (state saved), ERROR_CANCELLED when cancelled, or another Win32 error.
[[nodiscard]] DWORD add_download(const JobOptions& options, JobControl& control,
                                const StatusObserver& observer, DownloadId& id);

// Resumes from durable state (journal-led recovery).
[[nodiscard]] DWORD resume_download(const DownloadId& id, JobControl& control,
                                   const StatusObserver& observer);

// Cancels a download that is not running in this process.
[[nodiscard]] DWORD cancel_download(const DownloadId& id);

[[nodiscard]] DWORD list_downloads(std::vector<DownloadSummary>& out);
[[nodiscard]] DWORD download_status(const DownloadId& id, DownloadSummary& out);

} // namespace zeyqen::download
