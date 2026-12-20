#pragma once
#include <cstdint>

constexpr bool IsTargetRange(uint32_t rva, uint32_t length, uint32_t start, uint32_t span) {
    return rva >= start && uint64_t(rva) + length <= uint64_t(start) + span;
}
