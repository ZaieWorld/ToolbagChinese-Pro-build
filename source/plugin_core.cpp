// Plugin-only dictionary interface. This module never patches the host.
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include "translation_dictionary.h"

namespace {
std::unordered_map<std::string, std::string> translations;
std::mutex initMutex;
std::atomic<bool> ready{false};
std::atomic<bool> chinese{false};
}

extern "C" __declspec(dllexport) int __cdecl PluginApiVersion() { return 1; }

// 0 = ready, 1 = invalid path, 2 = file error, 3 = invalid dictionary.
extern "C" __declspec(dllexport) int __cdecl PluginInitialize(const wchar_t* path) {
    std::lock_guard<std::mutex> lock(initMutex);
    if (ready.load(std::memory_order_acquire)) return 0;
    if (!path || !*path) return 1;
    FILE* file = nullptr;
    if (_wfopen_s(&file, path, L"rb") || !file) return 2;
    if (fseek(file, 0, SEEK_END)) { fclose(file); return 2; }
    const long size = ftell(file);
    if (size <= 0 || size > 64 * 1024 * 1024 || fseek(file, 0, SEEK_SET)) {
        fclose(file);
        return 2;
    }
    try {
        std::string bytes(static_cast<size_t>(size), '\0');
        const bool read = fread(bytes.data(), 1, bytes.size(), file) == bytes.size();
        fclose(file);
        file = nullptr;
        if (!read) return 2;
        if (!ToolbagDictionary::Parse(bytes, translations)) return 3;
        ready.store(true, std::memory_order_release);
        return 0;
    } catch (...) {
        if (file) fclose(file);
        return 3;
    }
}

// 0 = success, 1 = not initialized, 2 = invalid language (0 English, 1 Chinese).
extern "C" __declspec(dllexport) int __cdecl PluginSetLanguage(int language) {
    if (language != 0 && language != 1) return 2;
    if (!ready.load(std::memory_order_acquire)) return 1;
    chinese.store(language == 1, std::memory_order_release);
    return 0;
}

// Returned dictionary pointers remain valid until the module is unloaded.
// Untranslated input is returned unchanged and remains owned by the caller.
extern "C" __declspec(dllexport) const char* __cdecl PluginTranslate(const char* text) {
    if (!text || !ready.load(std::memory_order_acquire) ||
        !chinese.load(std::memory_order_acquire)) return text;
    try {
        const auto found = translations.find(text);
        return found == translations.end() ? text : found->second.c_str();
    } catch (...) {
        return text;
    }
}
