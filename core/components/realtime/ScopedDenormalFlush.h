#pragma once

#include <cstdint>

namespace analog::realtime {

// Sets flush-to-zero and denormals-are-zero for the current thread while in scope,
// then restores the exact previous floating-point control state. Construct one on
// entry to every process() call. Supports x86-64 (MXCSR) and AArch64 (FPCR);
// on any other architecture it does nothing.
class ScopedDenormalFlush {
  public:
    ScopedDenormalFlush() noexcept;
    ~ScopedDenormalFlush() noexcept;

    ScopedDenormalFlush(const ScopedDenormalFlush &) = delete;
    ScopedDenormalFlush &operator=(const ScopedDenormalFlush &) = delete;
    ScopedDenormalFlush(ScopedDenormalFlush &&) = delete;
    ScopedDenormalFlush &operator=(ScopedDenormalFlush &&) = delete;

  private:
    std::uint64_t previousControlState_ = 0;
};

} // namespace analog::realtime
