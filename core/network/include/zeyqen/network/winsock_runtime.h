#pragma once

namespace zeyqen::network {

// RAII Winsock startup. Create exactly one per process (or one per test),
// before any socket is used, and let it outlive every socket.
class WinsockRuntime {
public:
    WinsockRuntime() noexcept;
    ~WinsockRuntime();

    WinsockRuntime(const WinsockRuntime&) = delete;
    WinsockRuntime& operator=(const WinsockRuntime&) = delete;
    WinsockRuntime(WinsockRuntime&&) = delete;
    WinsockRuntime& operator=(WinsockRuntime&&) = delete;

    [[nodiscard]] int error() const noexcept { return error_; }
    [[nodiscard]] bool ok() const noexcept { return error_ == 0; }

private:
    bool started_ = false;
    int error_ = 0;
};

} // namespace zeyqen::network
