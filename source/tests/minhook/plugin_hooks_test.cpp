#ifdef NDEBUG
#undef NDEBUG
#endif
#include <windows.h>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include "../../plugin_api.h"
#include "../../host_target_range.h"
#include "../../host_sha256.h"

static_assert(IsTargetRange(100, 32, 100, 32));
static_assert(!IsTargetRange(101, 32, 100, 32));
static_assert(!IsTargetRange(99, 1, 100, 32));
static_assert(!IsTargetRange(0xfffffff0u, 32, 0, 0xffffffffu));

static thread_local std::string observed;
__declspec(noinline) static void Primary(void*, const char* text) { observed = text; }
__declspec(noinline) static void Secondary(void*, const char* text) { observed = std::string("2:") + text; }
__declspec(noinline) static void Measure(void*, float* width, float* height, const char* text,
                                         int limit, bool single) {
    observed = text;
    *width = static_cast<float>(strlen(text) + limit);
    *height = single ? 1.0f : 2.0f;
}
using Compile = void (*)(void*, const char*);
using MeasureFn = void (*)(void*, float*, float*, const char*, int, bool);
static Compile volatile primaryCall = Primary, secondaryCall = Secondary;
static MeasureFn volatile measureCall = Measure;

int wmain(int argc, wchar_t** argv) {
    assert(argc == 2);
    // Entry fingerprint comparison accepts the expected digest and rejects changes.
    const BYTE sample[] = {'a', 'b', 'c'};
    {
        Sha256 hash;
        assert(hash.initialize() && hash.add(sample, sizeof(sample)));
        assert(hash.matches("BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD"));
    }
    {
        Sha256 hash;
        assert(hash.initialize() && hash.add(sample, sizeof(sample)));
        assert(!hash.matches("0000000000000000000000000000000000000000000000000000000000000000"));
    }
    // This test executable is not an allowlisted Toolbag image.
    assert(PluginCheckToolbag() == 10);
    assert(PluginAttachToolbag() == 10 && PluginHookStatus() == 0);
    void* p = reinterpret_cast<void*>(Primary);
    void* s = reinterpret_cast<void*>(Secondary);
    void* m = reinterpret_cast<void*>(Measure);
    // Reject missing targets and an uninitialized dictionary.
    assert(PluginAttachFontHooks(nullptr, s, m) == 2);
    assert(PluginAttachFontHooks(p, s, m) == 1);
    assert(PluginInitialize(argv[1]) == 0);
    // A failed second creation must leave the first target unhooked.
    int data = 0;
    assert(PluginAttachFontHooks(p, &data, m) == 4);
    assert(PluginHookStatus() == 0);
    primaryCall(nullptr, "Open");
    assert(observed == "Open");
    assert(PluginAttachFontHooks(p, s, m) == 0);
    assert(PluginAttachFontHooks(p, s, m) == 0 && PluginHookStatus() == 1);
    // Both compile callbacks and measurement must use the same language.
    assert(PluginSetLanguage(1) == 0);
    primaryCall(nullptr, "Open");
    assert(observed == "打开");
    secondaryCall(nullptr, "Save");
    assert(observed == "2:保存");
    float width = 0, height = 0;
    measureCall(nullptr, &width, &height, "Open", 3, true);
    assert(observed == "打开" && width == 9 && height == 1);
    assert(PluginSetLanguage(0) == 0);
    primaryCall(nullptr, "Open");
    assert(observed == "Open");
    // Concurrent callers see an original or translated string during switching.
    std::atomic<bool> running{true};
    std::atomic<int> calls{0}, errors{0};
    std::vector<std::thread> workers;
    for (int i = 0; i < 4; ++i) workers.emplace_back([&] {
        while (running.load()) {
            primaryCall(nullptr, "Open");
            if (observed != "Open" && observed != "打开") ++errors;
            ++calls;
        }
    });
    while (!calls.load()) std::this_thread::yield();
    for (int i = 0; i < 1000; ++i) {
        assert(PluginSetLanguage(1) == 0);
        assert(PluginSetLanguage(0) == 0);
    }
    running.store(false);
    for (auto& worker : workers) worker.join();
    assert(errors.load() == 0 && calls.load() > 0);
    // Disable restores original calls, and the resident hooks can be re-enabled.
    assert(PluginDisableFontHooks() == 0 && PluginHookStatus() == 2);
    primaryCall(nullptr, "Open");
    assert(observed == "Open");
    assert(PluginAttachFontHooks(p, s, m) == 0);
    assert(PluginSetLanguage(1) == 0);
    primaryCall(nullptr, "Open");
    assert(observed == "打开");
    assert(PluginDisableFontHooks() == 0);
    std::puts("Plugin hook lifecycle passed");
}
