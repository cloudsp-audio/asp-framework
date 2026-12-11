#pragma once

#include <cstddef>

namespace analog_test {

// Counts global operator new/delete calls made on the current thread while a scope is alive.
// Limitation: direct malloc/free calls are not visible to this counter.
class AllocationScope {
  public:
    AllocationScope() noexcept;
    ~AllocationScope();
    AllocationScope(const AllocationScope &) = delete;
    AllocationScope &operator=(const AllocationScope &) = delete;

    std::size_t count() const noexcept;
    // Bytes requested by the allocations made in this scope; frees are not subtracted.
    std::size_t bytesAllocated() const noexcept;
    // Frees made in this scope (with no frees, bytesAllocated() is the memory still held).
    std::size_t releaseCount() const noexcept;

  private:
    std::size_t startCount_;
    std::size_t startBytes_;
    std::size_t startReleases_;
};

} // namespace analog_test
