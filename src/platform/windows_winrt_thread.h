#pragma once

// For the files that use C++/WinRT.

#include <windows.h>

#include <objbase.h>

#include <winrt/base.h>

#include <thread>

namespace launcher {

// These calls want a thread without a window of its own, and wait there.
template <class F> void onOwnThread(F work) {
    // Kept from the first use on, because C++/WinRT keeps objects that live in it.
    static const HRESULT ready = [] {
        CO_MTA_USAGE_COOKIE cookie = nullptr;
        return CoIncrementMTAUsage(&cookie);
    }();
    if (FAILED(ready))
        return;
    std::thread([&] {
        try {
            work();
        } catch (const winrt::hresult_error&) {
            // What was found until then stays.
        }
    }).join();
}

} // namespace launcher
