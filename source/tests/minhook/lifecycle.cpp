// Hooks only a function in this test executable.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <MinHook.h>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>

using TargetFn = int (*)(int, int);
static TargetFn original = nullptr;

__declspec(noinline) static int Target(int a, int b) {
    volatile int value = a * 3 + b;
    return value;
}

__declspec(noinline) static int Detour(int a, int b) {
    return original(a, b) + 100;
}

static TargetFn volatile invoke = Target;

int main() {
    // Initialization and duplicate calls must expose their actual status.
    assert(MH_Initialize() == MH_OK);
    assert(MH_Initialize() == MH_ERROR_ALREADY_INITIALIZED);
    int nonExecutable = 0;
    assert(MH_CreateHook(&nonExecutable, reinterpret_cast<LPVOID>(Detour), nullptr) == MH_ERROR_NOT_EXECUTABLE);
    LPVOID trampoline = nullptr;
    const auto target = reinterpret_cast<LPVOID>(Target);
    const auto detour = reinterpret_cast<LPVOID>(Detour);
    assert(MH_CreateHook(target, detour, &trampoline) == MH_OK);
    original = reinterpret_cast<TargetFn>(trampoline);
    assert(MH_CreateHook(target, detour, nullptr) == MH_ERROR_ALREADY_CREATED);
    assert(original(4, 5) == 17 && invoke(4, 5) == 17);
    // Enable and disable must preserve arguments and restore the original result.
    assert(MH_EnableHook(target) == MH_OK);
    assert(MH_EnableHook(target) == MH_ERROR_ENABLED);
    assert(invoke(4, 5) == 117);
    assert(MH_DisableHook(target) == MH_OK);
    assert(MH_DisableHook(target) == MH_ERROR_DISABLED);
    assert(invoke(4, 5) == 17);

    // Concurrent calls may see either result while the test hook is toggled.
    std::atomic<bool> running{true};
    std::atomic<int> ready{0}, calls{0}, errors{0};
    std::vector<std::thread> workers;
    for (int i = 0; i < 4; ++i) workers.emplace_back([&] {
        ++ready;
        while (running.load()) {
            const int value = invoke(4, 5);
            if (value != 17 && value != 117) ++errors;
            ++calls;
        }
    });
    while (ready.load() != 4 || calls.load() == 0) std::this_thread::yield();
    for (int i = 0; i < 50; ++i) {
        assert(MH_EnableHook(target) == MH_OK);
        assert(MH_DisableHook(target) == MH_OK);
    }
    running.store(false);
    for (auto& worker : workers) worker.join();
    assert(calls.load() > 0 && errors.load() == 0);
    // Remove only after all test callers have stopped.
    assert(MH_RemoveHook(target) == MH_OK);
    assert(MH_RemoveHook(target) == MH_ERROR_NOT_CREATED);
    assert(MH_Uninitialize() == MH_OK);
    assert(MH_Uninitialize() == MH_ERROR_NOT_INITIALIZED);
    assert(invoke(4, 5) == 17);
    std::puts("MinHook isolated lifecycle passed");
}
