#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>

#include "Wavetable.h"

namespace anode::dsp
{

/** Every built-in table, built once per process and then shared read-only by all plugin
    instances and voices (about 5.3 MB each, see Wavetable::bytes()).

    - The constructor starts one background thread that builds the tables in order.
    - get() on any non-audio thread returns the table, building it on the spot (or waiting for
      the background thread to finish it) if it is not ready yet: std::call_once per table.
    - tryGet() is for the audio thread: one atomic load, nullptr while the table is still being
      built. Built tables are never modified or freed while the cache exists, so the raw pointer
      stays valid; the owner keeps the cache alive (a shared_ptr / SharedResourcePointer) for as
      long as any engine may read from it.
*/
class WavetableCache
{
public:
    WavetableCache()
    {
        worker = std::thread ([this]
        {
            for (int i = 0; i < WavetableBuilder::kNumBuiltins && ! stopping.load(); ++i)
                (void) get (i);
        });
    }

    ~WavetableCache()
    {
        stopping.store (true);
        if (worker.joinable())
            worker.join();
    }

    /** Any thread except the audio thread. May block while the table is being built. */
    const Wavetable* get (int index)
    {
        auto& e = entries[static_cast<size_t> (clampTo (index, 0, WavetableBuilder::kNumBuiltins - 1))];
        std::call_once (e.once, [&e, index]
        {
            auto table = std::make_unique<Wavetable>();
            WavetableBuilder::builtin (*table, index);
            e.table = std::move (table);
            e.ready.store (e.table.get(), std::memory_order_release);
        });
        return e.table.get();
    }

    /** Audio thread: wait-free, nullptr while not built yet. */
    const Wavetable* tryGet (int index) const noexcept
    {
        if (index < 0 || index >= WavetableBuilder::kNumBuiltins)
            return nullptr;
        return entries[static_cast<size_t> (index)].ready.load (std::memory_order_acquire);
    }

    bool allReady() const noexcept
    {
        for (const auto& e : entries)
            if (e.ready.load (std::memory_order_acquire) == nullptr)
                return false;
        return true;
    }

private:
    struct Entry
    {
        std::once_flag once;
        std::unique_ptr<Wavetable> table;
        std::atomic<const Wavetable*> ready { nullptr };
    };

    std::array<Entry, WavetableBuilder::kNumBuiltins> entries;
    std::atomic<bool> stopping { false };
    std::thread worker;
};

} // namespace anode::dsp
