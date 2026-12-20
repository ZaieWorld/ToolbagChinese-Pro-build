// Explicit allowlist for one inspected Toolbag executable. No work runs on load.
#include <windows.h>
#include <bcrypt.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include "plugin_api.h"
#include "host_target_range.h"
#include "host_sha256.h"

namespace {
constexpr const char* fileHash = "BEB32E5D4799CBB906235E51AE229A14F638A6B658980394AA207ED05F80E158";
constexpr uint32_t rvas[] = {15045856, 15046512, 15052464};
constexpr const char* codeHashes[] = {
    "5F7A54802F8DFB66F408AE755196D9E5EA196B74B491C56694E8D35E6E0630F1",
    "62A3C34B7C69154706EC06DC395CFBA2F20547984CFD9A6BFE4353DCFC30D63E",
    "4807A2959743746F30410F18C6BD83BAD912C70E1CDA94D9D9AE6078B87756E8"
};

// 0 match, 10 unsupported file, 13 read or hash error.
int CheckFile() {
    std::vector<wchar_t> path(32768);
    DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length >= path.size()) return 13;
    HANDLE file = CreateFileW(path.data(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return 13;
    Sha256 hash;
    bool ok = false;
    try {
        ok = hash.initialize();
        BYTE buffer[65536];
        DWORD count = 0;
        while (ok) {
            if (!ReadFile(file, buffer, sizeof(buffer), &count, nullptr)) { ok = false; break; }
            if (!count) break;
            ok = hash.add(buffer, count);
        }
        if (ok) {
            const bool match = hash.matches(fileHash);
            CloseHandle(file);
            return match ? 0 : 10;
        }
    } catch (...) {}
    CloseHandle(file);
    return 13;
}

// 11 invalid image/range, 12 changed entry bytes, 13 hash failure.
int ResolveTargets(void** targets) {
    const int file = CheckFile();
    if (file) return file;
    BYTE* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    if (!base) return 11;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew > 0x100000) return 11;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return 11;
    const auto* sections = IMAGE_FIRST_SECTION(nt);
    for (size_t i = 0; i < 3; ++i) {
        if (!IsTargetRange(rvas[i], 32, 0, nt->OptionalHeader.SizeOfImage)) return 11;
        bool executable = false;
        for (WORD j = 0; j < nt->FileHeader.NumberOfSections; ++j) {
            if ((sections[j].Characteristics & IMAGE_SCN_MEM_EXECUTE) &&
                IsTargetRange(rvas[i], 32, sections[j].VirtualAddress, sections[j].Misc.VirtualSize)) {
                executable = true;
                break;
            }
        }
        if (!executable) return 11;
        BYTE* address = base + rvas[i];
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(address, &region, sizeof(region)) || region.State != MEM_COMMIT ||
            (region.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
            !(region.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) ||
            reinterpret_cast<uintptr_t>(address) + 32 > reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize)
            return 11;
        // PAGE_EXECUTE alone does not permit reading the entry for hashing.
        if ((region.Protect & 0xff) == PAGE_EXECUTE) return 11;
        try {
            Sha256 hash;
            if (!hash.initialize() || !hash.add(address, 32)) return 13;
            if (!hash.matches(codeHashes[i])) return 12;
        } catch (...) { return 13; }
        targets[i] = address;
    }
    return 0;
}
}

extern "C" __declspec(dllexport) int __cdecl PluginCheckToolbag() {
    void* targets[3]{};
    try { return ResolveTargets(targets); } catch (...) { return 13; }
}

extern "C" __declspec(dllexport) int __cdecl PluginAttachToolbag() {
    void* targets[3]{};
    try {
        const int result = ResolveTargets(targets);
        if (result) return result;
        return PluginAttachFontHooks(targets[0], targets[1], targets[2]);
    } catch (...) { return 13; }
}
