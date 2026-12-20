#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <vector>

namespace zygote::pitch
{
/** Integer-sample delay line; capacity fixed in prepare(). push() then read(d) returns the sample
    written d pushes ago (d = 0: the sample just pushed). */
class DelayLine
{
public:
    void prepare (int maxDelay)
    {
        buffer.assign ((std::size_t) std::max (1, maxDelay + 1), 0.0);
        pos = 0;
    }
    void reset() noexcept
    {
        std::fill (buffer.begin(), buffer.end(), 0.0);
        pos = 0;
    }
    void push (double x) noexcept
    {
        pos = (pos + 1 == buffer.size()) ? 0 : pos + 1;
        buffer[pos] = x;
    }
    [[nodiscard]] double read (int delay) const noexcept
    {
        const std::size_t size = buffer.size();
        const std::size_t d = (std::size_t) std::clamp (delay, 0, (int) size - 1);
        return buffer[(pos + size - d) % size];
    }

private:
    std::vector<double> buffer;
    std::size_t pos = 0;
};

/** Lock-free single-producer / single-consumer triple buffer for snapshots (audio thread writes,
    GUI reads). The writer never blocks; the reader gets the newest complete snapshot. */
template <typename T>
class TripleBuffer
{
public:
    /** Audio thread: the slot to fill, then publish(). */
    T& writeSlot() noexcept { return slots[(std::size_t) writeIndex]; }
    void publish() noexcept
    {
        writeIndex = middle.exchange (writeIndex | kFresh, std::memory_order_acq_rel) & kIndexMask;
    }
    /** Reader thread: true and a copy if a new snapshot was published since the last read. */
    bool read (T& out) noexcept
    {
        if ((middle.load (std::memory_order_acquire) & kFresh) == 0)
            return false;
        readIndex = middle.exchange (readIndex, std::memory_order_acq_rel) & kIndexMask;
        out = slots[(std::size_t) readIndex];
        return true;
    }

private:
    static constexpr int kFresh = 4, kIndexMask = 3;
    std::array<T, 3> slots {};
    int writeIndex = 0, readIndex = 1;
    std::atomic<int> middle { 2 };
};

} // namespace zygote::pitch
