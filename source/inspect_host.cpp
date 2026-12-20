// Offline analysis only. The installer and DLL entry points are excluded.
#define TOOLBAG_READONLY_ANALYZER
#include "hook.cpp"
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <array>

static bool Fits(size_t offset, size_t size, size_t total) {
    return offset <= total && size <= total - offset;
}

static std::vector<BYTE> ReadImage(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Cannot open input file");
    const std::streamoff length = file.tellg();
    if (length < static_cast<std::streamoff>(sizeof(IMAGE_DOS_HEADER)) || length > 1024LL * 1024 * 1024)
        throw std::runtime_error("Invalid file size");
    std::vector<BYTE> bytes(static_cast<size_t>(length));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), length))
        throw std::runtime_error("Cannot read input file");
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(bytes.data());
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 ||
        !Fits(dos->e_lfanew, sizeof(IMAGE_NT_HEADERS64), bytes.size()))
        throw std::runtime_error("Invalid DOS header");
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(bytes.data() + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt->FileHeader.SizeOfOptionalHeader < sizeof(IMAGE_OPTIONAL_HEADER64))
        throw std::runtime_error("Expected x64 PE32+");
    const size_t imageSize = nt->OptionalHeader.SizeOfImage;
    const size_t headers = nt->OptionalHeader.SizeOfHeaders;
    const auto* sections = IMAGE_FIRST_SECTION(nt);
    const size_t sectionOffset = reinterpret_cast<const BYTE*>(sections) - bytes.data();
    if (!imageSize || imageSize > 1024ULL * 1024 * 1024 || headers > imageSize ||
        headers > bytes.size() || !Fits(sectionOffset,
        size_t(nt->FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER), bytes.size()))
        throw std::runtime_error("Invalid image layout");
    std::vector<BYTE> image(imageSize);
    memcpy(image.data(), bytes.data(), headers);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const auto& s = sections[i];
        if (!Fits(s.PointerToRawData, s.SizeOfRawData, bytes.size()) ||
            !Fits(s.VirtualAddress, s.SizeOfRawData, image.size()))
            throw std::runtime_error("Invalid section range");
        if (s.SizeOfRawData) memcpy(image.data() + s.VirtualAddress,
                                  bytes.data() + s.PointerToRawData, s.SizeOfRawData);
    }
    // Rebase only the analysis buffer so existing locator code can follow pointers.
    const auto dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    const uint64_t delta = reinterpret_cast<uint64_t>(image.data()) - nt->OptionalHeader.ImageBase;
    if (!dir.Size || !Fits(dir.VirtualAddress, dir.Size, image.size()))
        throw std::runtime_error("Missing or invalid relocations");
    size_t p = dir.VirtualAddress, end = p + dir.Size;
    while (p < end) {
        if (!Fits(p, sizeof(IMAGE_BASE_RELOCATION), end)) throw std::runtime_error("Invalid relocation block");
        IMAGE_BASE_RELOCATION block{};
        memcpy(&block, image.data() + p, sizeof(block));
        if (block.SizeOfBlock < sizeof(block) || block.SizeOfBlock % 2 || !Fits(p, block.SizeOfBlock, end))
            throw std::runtime_error("Invalid relocation size");
        for (size_t q = p + sizeof(block); q < p + block.SizeOfBlock; q += 2) {
            WORD entry{};
            memcpy(&entry, image.data() + q, sizeof(entry));
            const unsigned type = entry >> 12;
            if (type == IMAGE_REL_BASED_ABSOLUTE) continue;
            if (type != IMAGE_REL_BASED_DIR64) throw std::runtime_error("Unsupported relocation type");
            const size_t at = size_t(block.VirtualAddress) + (entry & 0xfff);
            if (!Fits(at, sizeof(uint64_t), image.size())) throw std::runtime_error("Invalid relocation address");
            uint64_t value{};
            memcpy(&value, image.data() + at, sizeof(value));
            value += delta;
            memcpy(image.data() + at, &value, sizeof(value));
        }
        p += block.SizeOfBlock;
    }
    return image;
}

struct ArgumentUse {
    int reads = 0;
    int writes = 0;
    int addresses = 0;
    int firstRead = -1;
};

struct ArgumentClues {
    std::array<ArgumentUse, 4> registers{};
    int directCalls = 0;
};

static ArgumentClues InspectArguments(BYTE* entry, BYTE* end) {
    constexpr ZydisRegister args[] = {ZYDIS_REGISTER_RCX, ZYDIS_REGISTER_RDX,
                                      ZYDIS_REGISTER_R8, ZYDIS_REGISTER_R9};
    ArgumentClues clues;
    size_t offset = 0;
    while (offset < 0x90 && entry + offset < end) {
        DecodedInstruction decoded;
        if (!DecodeInstruction(entry + offset, static_cast<size_t>(end - entry - offset), decoded)) break;
        BYTE* target = nullptr;
        if (IsDirectCall(entry + offset, decoded, target)) ++clues.directCalls;
        for (ZyanU8 i = 0; i < decoded.instruction.operand_count_visible; ++i) {
            const auto& op = decoded.operands[i];
            for (size_t a = 0; a < 4; ++a) {
                auto& use = clues.registers[a];
                auto matches = [&](ZydisRegister reg) {
                    return reg != ZYDIS_REGISTER_NONE &&
                        ZydisRegisterGetLargestEnclosing(ZYDIS_MACHINE_MODE_LONG_64, reg) == args[a];
                };
                if (op.type == ZYDIS_OPERAND_TYPE_REGISTER && matches(op.reg.value)) {
                    if (op.actions & ZYDIS_OPERAND_ACTION_MASK_READ) {
                        ++use.reads;
                        if (use.firstRead < 0) use.firstRead = static_cast<int>(offset);
                    }
                    if (op.actions & ZYDIS_OPERAND_ACTION_MASK_WRITE) ++use.writes;
                } else if (op.type == ZYDIS_OPERAND_TYPE_MEMORY &&
                           (matches(op.mem.base) || matches(op.mem.index))) {
                    ++use.addresses;
                    if (use.firstRead < 0) use.firstRead = static_cast<int>(offset);
                }
            }
        }
        offset += decoded.instruction.length;
        if (decoded.instruction.meta.category == ZYDIS_CATEGORY_RET) break;
    }
    return clues;
}

static void PrintArguments(BYTE* entry, BYTE* end) {
    const char* names[] = {"RCX", "RDX", "R8", "R9"};
    const auto clues = InspectArguments(entry, end);
    for (size_t i = 0; i < 4; ++i) {
        const auto& use = clues.registers[i];
        printf("  %s read=%d write=%d address=%d first-read-offset=%d\n",
               names[i], use.reads, use.writes, use.addresses, use.firstRead);
    }
    printf("  Direct calls in linear window: %d\n", clues.directCalls);
}

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc != 2) throw std::runtime_error("Usage: inspect_host.exe <PE file> | --self-test");
        if (wcscmp(argv[1], L"--self-test") == 0) {
            BYTE code[16] = {0xe8, 0x05, 0, 0, 0, 0xc3};
            DecodedInstruction decoded;
            BYTE* target = nullptr;
            if (!DecodeInstruction(code, sizeof(code), decoded) ||
                !IsDirectCall(code, decoded, target) || target != code + 10)
                throw std::runtime_error("Decoder self-test failed");
            BYTE args[] = {0x48, 0x85, 0xd2, 0x4c, 0x89, 0xcb, 0xc3};
            const auto clues = InspectArguments(args, args + sizeof(args));
            if (clues.registers[0].reads != 0 || clues.registers[1].reads < 1 ||
                clues.registers[3].reads != 1 || clues.directCalls != 0)
                throw std::runtime_error("Argument self-test failed");
            puts("Decoder self-test passed");
            return 0;
        }
        auto image = ReadImage(argv[1]);
        BYTE* base = image.data();
        BYTE *begin = nullptr, *end = nullptr;
        if (!ResolveCodeRange(base, begin, end)) throw std::runtime_error("No executable section");
        BYTE* table = ResolveVtableByName(base, ".?AVText@mset@@");
        if (!table) throw std::runtime_error("Text vtable not found");
        BYTE* draw = ResolveTextDrawMethod(table, begin, end);
        printf("Text vtable RVA: %llu\n", static_cast<unsigned long long>(table - base));
        if (!draw) throw std::runtime_error("Text draw target missing or ambiguous");
        const auto score = ScoreTextMethod(draw, begin, end);
        printf("Draw RVA: %llu\nCompile candidates: %d\nMeasure candidates: %d\n",
               static_cast<unsigned long long>(draw - base), score.compileTargets, score.measureTargets);
        std::vector<BYTE*> calls;
        if (!CollectReachableCalls(draw, begin, end, calls)) throw std::runtime_error("Call walk failed");
        for (BYTE* call : calls) {
            if (!IsExecutableAddress(call, begin, end)) continue;
            if (LooksLikeFontCompileFunction(call, begin, end)) {
                printf("Compile candidate RVA: %llu\n", static_cast<unsigned long long>(call - base));
                PrintArguments(call, end);
            }
            if (LooksLikeMeasureFunction(call, end)) {
                printf("Measure candidate RVA: %llu\n", static_cast<unsigned long long>(call - base));
                PrintArguments(call, end);
            }
        }
        return 0;
    } catch (const std::exception& error) {
        fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
