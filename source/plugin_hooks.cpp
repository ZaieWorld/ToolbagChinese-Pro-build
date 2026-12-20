// Explicit, process-resident hooks. Loading this DLL does not install hooks.
#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <mutex>
#include "plugin_api.h"

namespace {
using Compile = void (__cdecl*)(void*, const char*);
using Measure = void (__cdecl*)(void*, float*, float*, const char*, int, bool);
std::atomic<Compile> compileOriginal[2]{};
std::atomic<Measure> measureOriginal{};
void* targets[3]{};
bool created[3]{};
bool minhookReady = false;
// 0 idle, 1 active, 2 disabled, 3 faulted.
int state = 0;
std::mutex hookMutex;

void __cdecl Primary(void* self, const char* text) {
    compileOriginal[0].load(std::memory_order_acquire)(self, PluginTranslate(text));
}
void __cdecl Secondary(void* self, const char* text) {
    compileOriginal[1].load(std::memory_order_acquire)(self, PluginTranslate(text));
}
void __cdecl MeasureText(void* self, float* width, float* height, const char* text,
                         int limit, bool singleLine) {
    measureOriginal.load(std::memory_order_acquire)(self, width, height, PluginTranslate(text), limit, singleLine);
}

// Never remove an enabled hook or free a trampoline after publication.
bool DisableOwned() {
    bool clean = true;
    for (int i = 0; i < 3; ++i) {
        if (!created[i]) continue;
        const auto result = MH_DisableHook(targets[i]);
        if (result != MH_OK && result != MH_ERROR_DISABLED) clean = false;
        if (MH_QueueDisableHook(targets[i]) != MH_OK) clean = false;
    }
    return clean;
}
}

extern "C" __declspec(dllexport) int __cdecl PluginHookStatus() {
    std::lock_guard<std::mutex> lock(hookMutex);
    return state;
}

// 0 success, 1 dictionary not ready, 2 invalid targets, 3 library/pin failure,
// 4 creation failed, 5 enable failed, 6 faulted, 7 different targets.
extern "C" __declspec(dllexport) int __cdecl PluginAttachFontHooks(void* primary,
                                                                  void* secondary,
                                                                  void* measure) {
    std::lock_guard<std::mutex> lock(hookMutex);
    if (state == 3) return 6;
    if (!primary || !secondary || !measure || primary == secondary ||
        primary == measure || secondary == measure) return 2;
    if (state != 0) {
        if (targets[0] != primary || targets[1] != secondary || targets[2] != measure) return 7;
        if (state == 1) return 0;
    }
    if (PluginSetLanguage(0) != 0) return 1;
    if (!minhookReady) {
        if (MH_Initialize() != MH_OK) return 3;
        minhookReady = true;
    }
    HMODULE pinned = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&Primary), &pinned)) return 3;

    if (state == 0) {
        targets[0] = primary; targets[1] = secondary; targets[2] = measure;
        void* replacements[] = {reinterpret_cast<void*>(&Primary), reinterpret_cast<void*>(&Secondary),
                                reinterpret_cast<void*>(&MeasureText)};
        void* originals[3]{};
        for (int i = 0; i < 3; ++i) {
            if (MH_CreateHook(targets[i], replacements[i], &originals[i]) != MH_OK) {
                bool clean = true;
                for (int j = i - 1; j >= 0; --j) {
                    if (MH_RemoveHook(targets[j]) == MH_OK) created[j] = false;
                    else clean = false;
                }
                if (!clean) state = 3;
                return 4;
            }
            created[i] = true;
        }
        compileOriginal[0].store(reinterpret_cast<Compile>(originals[0]), std::memory_order_release);
        compileOriginal[1].store(reinterpret_cast<Compile>(originals[1]), std::memory_order_release);
        measureOriginal.store(reinterpret_cast<Measure>(originals[2]), std::memory_order_release);
    }
    for (int i = 0; i < 3; ++i) {
        if (MH_QueueEnableHook(targets[i]) != MH_OK) {
            state = DisableOwned() ? 2 : 3;
            return 5;
        }
    }
    if (MH_ApplyQueued() != MH_OK) {
        state = DisableOwned() ? 2 : 3;
        return 5;
    }
    state = 1;
    return 0;
}

extern "C" __declspec(dllexport) int __cdecl PluginDisableFontHooks() {
    std::lock_guard<std::mutex> lock(hookMutex);
    PluginSetLanguage(0);
    if (state == 0 || state == 2) return 0;
    if (!DisableOwned()) { state = 3; return 8; }
    state = 2;
    return 0;
}
