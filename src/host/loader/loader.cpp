#include "loader.hpp"
#include "controller.hpp"
#include <thread>
#include <future>
#include <iostream>
#include <cstdio>
#include <cstring>
#include <optional>
#include <regex>
#include <vector>
#ifdef __linux__
#include <dlfcn.h>
#include <link.h>
#else
#include <Psapi.h>
#pragma comment (lib, "Psapi.lib")//GetModuleInformation
#pragma comment (lib, "version.lib") //GetFileVersionInfoSize
#endif
#include "ptraccess.h" // IsBadReadPtr
//template class intercept::types::rv_allocator<intercept::__internal::gsFunction>;
//template class intercept::types::rv_allocator<intercept::__internal::gsOperator>;
//template class intercept::types::rv_allocator<intercept::__internal::gsNular>;
//template class intercept::types::rv_allocator<intercept::__internal::game_functions>;
//template class intercept::types::rv_allocator<intercept::__internal::game_operators>;

#ifdef LOADER_DEBUG
#define DEBUG_PTR(n) std::cerr << "intercept::loader: " << #n << ": 0x" << std::hex << n << std::endl
#else
#define DEBUG_PTR(n)
#endif

#include "MemorySection.hpp"
#include "StateTypes.hpp"

// Old code for dynamic dispatch, allowing to support structure size changes for different game versions

// CommandScan.cpp -> implementation in CommandScan.hpp
extern void DoCommandScanBase(intercept::loader& ldr, game_state* gameStatePtr);
// CommandScan214.cpp
//extern void DoCommandScan214(intercept::loader& ldr, game_state* gameStatePtr);
// CommandTypesDynamic.hpp
//bool CT_Is214 = false;

namespace intercept {

    loader::loader() = default;

    bool loader::get_function(std::string_view function_name_, unary_function & function_, std::string_view arg_signature_) {
        if (const auto it = _unary_operators.find(function_name_); it != _unary_operators.end()) {
            for (const auto &op : it->second) {
                const auto op_rhs_type = op.op->get_arg_type().type();
                if (op_rhs_type.count(arg_signature_) || op_rhs_type.count("ANY"sv)) {
                    function_ = reinterpret_cast<unary_function>(op.op->procedure_addr);
                    return true;
                }
            }
            return false;
        }
        return false;
    }

    bool loader::get_function(std::string_view function_name_, unary_function & function_) {
        if (const auto it = _unary_operators.find(function_name_); it != _unary_operators.end()) {
            function_ = reinterpret_cast<unary_function>(it->second[0].op->procedure_addr);
            return true;
        }
        return false;
    }

    bool loader::get_function(std::string_view function_name_, binary_function & function_) {
        if (const auto it = _binary_operators.find(function_name_); it != _binary_operators.end()) {
            function_ = reinterpret_cast<binary_function>(it->second[0].op->procedure_addr);
            return true;
        }
        return false;
    }

    bool loader::get_function(std::string_view function_name_, binary_function & function_, std::string_view arg1_signature_, std::string_view arg2_signature_) {
        if (const auto it = _binary_operators.find(function_name_); it != _binary_operators.end()) {
            for (const auto &op : it->second) {
                const auto op_lhs_type = op.op->get_arg1_type().type();
                const auto op_rhs_type = op.op->get_arg2_type().type();
                if ((op_lhs_type.count(arg1_signature_) || op_lhs_type.count("ANY"sv)) && (op_rhs_type.count(arg2_signature_) || op_rhs_type.count("ANY"sv))) {
                    function_ = reinterpret_cast<binary_function>(op.op->procedure_addr);
                    return true;
                }
            }
            return false;
        }
        return false;
    }

    bool loader::get_function(std::string_view function_name_, nular_function & function_) {
        if (const auto it = _nular_operators.find(function_name_); it != _nular_operators.end()) {
            function_ = reinterpret_cast<nular_function>(it->second[0].op->procedure_addr);
            return true;
        }
        return false;
    }

    static bool is_valid_gamestate(gamestate_partial* p) {
        if (p == nullptr || IsBadReadPtrTyped(p)) return false;
        return p->is_valid();
    }

    static const char* getRTTIName(uintptr_t classInstanceWithVtablePtr) {
        class v1 {
            virtual void doStuff() {}
        };
        class v2 : public v1 {
            virtual void doStuff() {}
        };

        if (IsBadReadPtr(*(void**)classInstanceWithVtablePtr, sizeof(uintptr_t)))
        {
            return "";
        }


        v2* v = (v2*)classInstanceWithVtablePtr;
        try {
            // Validate that we have a RTTI enabled type
            if (!*reinterpret_cast<uintptr_t*>(classInstanceWithVtablePtr))  // vtable points to nothing, if it were a vtable there would be a function pointer there
                return "";

            auto& typex = typeid(*v);
#ifdef __GNUC__
            auto test = typex.name();
#else
            auto test = typex.raw_name();
#endif
            return test;
        } catch (std::bad_typeid) {
            return "";
        }
    };

    static std::future<uintptr_t> startAllocatorSearch(const MemorySections& memorySections)
    {
#ifdef __linux__
        auto future_stringOffset = std::async([&]() {
            auto offs = memorySections.findInMemory("12MemFunctions", 15);
#ifdef LOADER_DEBUG
            auto prefix = "intercept::loader";
            fprintf(stderr, "%s: stringSearch: %s\n%s: stringOffset: %p\n", prefix, "12MemFunctions", prefix, reinterpret_cast<void*>(offs));
#endif
            return offs;
        });
#else
        auto future_stringOffset = std::async([&]() {
            return memorySections.findInMemory("tbb4malloc_bi", 13);
        });
#endif

        //Second part of finding the allocator. Done here so the second memorySearch is done when we are done parsing the Nulars

        auto future_allocatorVtablePtr = std::async(std::launch::deferred, [&memorySections, fut_stringOffset = std::move(future_stringOffset)]() mutable -> uintptr_t {
            uintptr_t stringOffset = fut_stringOffset.get();
#ifndef __linux__



            // stringOffset = char[] tbb4malloc
            // Find next pointer
            while (
                ((*(uintptr_t*)stringOffset) & 0xFFF0000000000000) != 0      // Bad address
                || ((*(uintptr_t*)stringOffset) & ~0xFFF0000000000000) == 0  // Not an address (align)
            )
                stringOffset += sizeof(uintptr_t);

            // Should be RTTI locator, followed by vtable

            // #TODO vtable first entry points to .text section
            // The pointer above vtable, is the RTTI locator in .rdata, wóuld be easy if we had the sections seperately listed.

            // We are looking for read-only followed by RX


            auto IsValidVtableWithRTTI = [&memorySections](uintptr_t vtable) {
                // First pointer is in .text, RX the first vtable function/destructor
                // Previous pointer is .rdata, R the RTTI Locator

                // Precondition, vtable is valid read ptr

                auto funcPtr = memorySections.GetSectionByAddress(*(uintptr_t*)vtable);
                auto locatorPtr = memorySections.GetSectionByAddress(*(uintptr_t*)(vtable - sizeof(uintptr_t)));

                if (!funcPtr || !locatorPtr)
                    return false;

                if (!(funcPtr->access & MemorySection::SectionAccess::X))  // X must be
                    return false;
                if ((locatorPtr->access & ~MemorySection::SectionAccess::R))  // WX must not be
                    return false;

                return true;
            };

            while (!IsValidVtableWithRTTI(stringOffset))
            {
                stringOffset += sizeof(uintptr_t);
            }

            // We now have _a_ vtable, lets hope that's it.


            return stringOffset;
#elif defined(_LINUX64) || (defined(__linux__) && defined(__x86_64__))
                if (!stringOffset) return 0;
                bool oldCompiler = *reinterpret_cast<uintptr_t*>(stringOffset - 8) == stringOffset;

                if (oldCompiler) {
                    uintptr_t vtableStart = stringOffset + 0x20;
                    return vtableStart;
                }

                // Itanium C++ ABI layout:
                // _ZTI12MemFunctions holds [type_info vtable, &_ZTS12MemFunctions]
                // _ZTV12MemFunctions holds [offset_to_top, &_ZTI12MemFunctions, vtableSlot0...]
                auto nameRef = memorySections.findInMemory(reinterpret_cast<char*>(&stringOffset), sizeof(uintptr_t));
                if (!nameRef) return 0;

                uintptr_t typeInfo = nameRef - sizeof(uintptr_t);
                auto vtableTypeInfoSlot = memorySections.findInMemory(reinterpret_cast<char*>(&typeInfo), sizeof(uintptr_t));
                if (vtableTypeInfoSlot) {
                    return vtableTypeInfoSlot + sizeof(uintptr_t);
                }

                // Legacy heuristic fallback for older Linux server builds
                auto ref = nameRef + 8;
                ref = memorySections.findInMemory(reinterpret_cast<char*>(&ref), sizeof(uintptr_t));
                if (!ref) return 0;
                return ref - 0x108;
#else
                static_assert(false, "32bit linux Not supported anymore intentional compile fail") return 0;
            //uintptr_t vtableStart = stringOffset - (0x09D20C70 - 0x09D20BE8);
            //return vtableStart;
            //return (findInMemory(reinterpret_cast<char*>(&vtableStart), 4));
#endif
        });

        return future_allocatorVtablePtr;
    }

    static std::pair<std::future<uintptr_t>, std::future<uintptr_t>> startPoolAllocatorSearch(const MemorySections& memorySections) {
#if _WIN64 || __X86_64__
        auto future_poolFuncAlloc = std::async([&]() {
            auto result = memorySections.findInMemoryPattern("\x40\x53\x48\x83\xEC\x20\xFF\x41\x60\x48\x8B\x41\x08\x48\x8B\xD9\x48\x3B\xC1\x74\x0B\x48\x85\xC0\x74\x06\x48\x83\xC0\xE0\x75\x2B\x48\x8D\x41\x18\x48\x8B\x49\x20\x48\x3B\xC8\x74\x0E\x48\x85\xC9\x74\x09\x48\x8D\x41\xE0\x48\x85\xC0\x75\x10\x48\x8B\xCB\xE8\x00\x00\x00\x00\x84\xC0\x0F\x84\x00\x00\x00\x00\x4C\x8B\x43\x08\x32\xC9\x45\x33\xD2\x4C\x3B\xC3\x74\x0B\x4D\x85\xC0\x74\x06\x49\x83\xC0\xE0\x75\x2A\x4C\x8B\x43\x20\x48\x8D\x43\x18\x4C\x3B\xC0", "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx????xxxx????xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
            if (!result)  //vc143
            {
                result = memorySections.findInMemoryPattern("\x48\x89\x5C\x24\x00\x48\x89\x74\x24\x00\x57\x48\x83\xEC\x20\xFF\x41\x60\x33\xF6\x48\x8B\x41\x08\x48\x8B\xD9\x48\x3B\xC1\x74\x0F\x48\x85\xC0\x74\x0A\x48\x83\xC0\xE0\x0F\x85\x00\x00\x00\x00\x48\x8B\x41\x20\x48\x8D\x79\x18\x48\x3B\xC7\x74\x0F\x48\x85\xC0\x74\x0A\x48\x83\xC0\xE0\x0F\x85\x00\x00\x00\x00\x48\x63\x51\x58\x48\x8B\x0D\x00\x00\x00\x00\x4C\x8B\xC2\x48\x8B\x01\xFF\x50\x38\x48\x8B\xD0\x48\x89\x70\x28\x48\x83\xC0\x20\x48\x89\x30\x48\x85\xD2\x0F\x84\x00\x00\x00\x00\x89\x32\x89\x72\x10\x48\x89\x5A\x08\x48\x8B\x4F\x08", "xxxx?xxxx?xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx????xxxxxxxxxxxxxxxxxxxxxxxx????xxxxxxx????xxxxxxxxxxxxxxxxxxxxxxxxxxxx????xxxxxxxxxxxxx");
                if (!result)
                { // diag exe
                    result = memorySections.findInMemoryPattern("\x48\x89\x5C\x24\x00\x48\x89\x74\x24\x00\x57\x48\x83\xEC\x20\xFF\x41\x60\x33\xF6\x48\x8B\x41\x08\x48\x8B\xD9\x48\x3B\xC1\x74\x0F\x48\x85\xC0\x74\x0A\x48\x83\xC0\xE0\x0F\x85\x00\x00\x00\x00\x48\x8B\x41\x20\x48\x8D\x79\x18\x48\x3B\xC7\x74\x0F\x48\x85\xC0\x74\x0A\x48\x83\xC0\xE0\x0F\x85\x00\x00\x00\x00\x48\x63\x51\x58\x48\x8B\x0D\x00\x00\x00\x00\x4C\x8B\xC2\x48\x8B\x01\xFF\x50\x38\x8B\x4B\x00\x48\x8B\xD0\x01\x0D\x00\x00\x00\x00\x48\x89\x70\x28\x48\x89\x70\x20\x4C\x8D\x40\x20\x48\x85\xC0\x0F\x84\x00\x00\x00\x00\x89\x30\x89\x70\x10\x48\x89\x58\x08\x48\x8B\x4F\x08\x4C\x89\x01\x48\x8B\x47\x08\x49\x89\x38\x48\x89\x42\x28\xFF\x47\x10\x4C\x89\x47\x08\x44\x8B\x43\x5C\x44\x8B\x4B\x54\x41\xFF\xC8", "xxxx?xxxx?xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx????xxxxxxxxxxxxxxxxxxxxxxxx????xxxxxxx????xxxxxxxxxxx?xxxxx????xxxxxxxxxxxxxxxxx????xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
                }
            }

            if (!result)
            {
                result = memorySections.findInMemoryPattern("\x48\x89\x5C\x24\x00\x48\x89\x74\x24\x00\x57\x48\x83\xEC\x20\xFF\x41\x00\x33\xF6\x48\x8B\x41\x00\x48\x8B\xD9\x48\x3B\xC1\x74\x00\x48\x85\xC0\x74\x00\x48\x83\xC0\xE0\x0F\x85\x00\x00\x00\x00\x48\x8B\x41\x00\x48\x8D\x79\x00\x48\x3B\xC7\x74\x00\x48\x85\xC0\x74\x00\x48\x83\xC0\xE0\x0F\x85\x00\x00\x00\x00\x48\x63\x51\x00\x48\x8B\x0D\x00\x00\x00\x00\x4C\x8B\xC2\x48\x8B\x01\xFF\x50\x00\x4C\x8B\xC0\x48\x85\xC0\x0F\x84\x00\x00\x00\x00\x48\x89\x70\x00\x48\x8D\x50\x00\x48\x89\x70\x00\x48\x85\xC0\x89\x30\x48\x0F\x44\xD6\x89\x70\x00\x48\x89\x58\x00\x48\x8B\x47\x00\x48\x89\x10\x48\x8B\x47\x00\x49\x89\x40\x00\x49\x89\x78\x00\xFF\x47\x00\x48\x89\x57\x00\x44\x8B\x4B\x00\x8B\x53\x00\x41\xFF\xC9\x4C\x63\x53\x00\x44\x0F\xAF\xCA\x49\x83\xC2\x30\x4D\x03\xD0\x49\x8B\xCA\x4D\x03\xCA\x4D\x3B\xD1\x73\x00\x66\x66\x66\x0F\x1F\x84\x00\x00\x00\x00\x00\x8B\xC2\x48\x03\xC1", "xxxx?xxxx?xxxxxxx?xxxxx?xxxxxxx?xxxx?xxxxxx????xxx?xxx?xxxx?xxxx?xxxxxx????xxx?xxx????xxxxxxxx?xxxxxxxx????xxx?xxx?xxx?xxxxxxxxxxx?xxx?xxx?xxxxxx?xxx?xxx?xx?xxx?xxx?xx?xxxxxx?xxxxxxxxxxxxxxxxxxxxx?xxxxxxx????xxxxx");
            }

            return result;
        });
        auto future_poolFuncDealloc = std::async([&]() {
            auto result = memorySections.findInMemoryPattern("\x48\x85\xD2\x0F\x84\x00\x00\x00\x00\x53\x48\x83\xEC\x20\x48\x63\x41\x58\x48\x89\x7C\x24\x00\x48\x8B\xFA\x48\xFF\xC8\x48\x8B\xD9\x48\x23\xC2\x48\x2B\xF8\x83\x3F\x00\x74\x28\x48\x8D\x0D\x00\x00\x00\x00\xE8\x00\x00\x00\x00\x44\x8B\x07\x48\x8D\x0D\x00\x00\x00\x00\x48\x8B\xD7\x48\x8B\x7C\x24\x00\x48\x83\xC4\x20\x5B\xE9\x00\x00\x00\x00\x48\x8B\x47\x18\x48\x89\x02\x48\x83\x7F\x00\x00\x48\x89\x57\x18\x0F\x94\xC0\x48\x89\x7A\x08\xFF\x4F\x10\x41\x0F\x94\xC0\x84\xC0\x74\x46\x48\x8B\x4F\x28\x48\x8B\x47\x20\x48\x8D\x57\x20\x48\x89\x01\x48\x8B\x42\x08\x48\x8B\x0A", "xxxxx????xxxxxxxxxxxxx?xxxxxxxxxxxxxxxxxxxxxxx????x????xxxxxx????xxxxxxx?xxxxxx????xxxxxxxxxx??xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
            if (!result)  //vc143
                result = memorySections.findInMemoryPattern("\x48\x85\xD2\x0F\x84\x00\x00\x00\x00\x53\x48\x83\xEC\x20\x48\x63\x41\x58\x48\x8B\xD9\x48\xFF\xC8\x48\x89\x7C\x24\x00\x48\x23\xC2\x48\x8B\xFA\x48\x2B\xF8\x83\x3F\x00\x74\x28\x48\x8D\x0D\x00\x00\x00\x00\xE8\x00\x00\x00\x00\x44\x8B\x07\x48\x8D\x0D\x00\x00\x00\x00\x48\x8B\xD7\x48\x8B\x7C\x24\x00\x48\x83\xC4\x20\x5B\xE9\x00\x00\x00\x00\x48\x8B\x47\x18\x48\x89\x02\x48\x8B\x4F\x18\x48\x89\x57\x18\x48\x89\x7A\x08\x8B\x57\x10\xFF\xCA\x48\x89\x6C\x24\x00\x33\xED\x89\x57\x10\x48\x85\xC9\x75\x4C\x48\x8B\x4F\x28\x4C\x8D\x47\x20\x49\x8B\x00\x48\x89\x01\x49\x8B\x08\x49\x8B\x40\x08\x48\x89\x41\x08", "xxxxx????xxxxxxxxxxxxxxxxxxx?xxxxxxxxxxxxxxxxx????x????xxxxxx????xxxxxxx?xxxxxx????xxxxxxxxxxxxxxxxxxxxxxxxxxxx?xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");

            return result;
        });
#else

#ifdef __linux__
        //No known patterns for the linux pool allocator yet, report "not found" (0) - the futures are never consumed on linux
        auto future_poolFuncAlloc = std::async(std::launch::deferred, []() -> uintptr_t { return 0; });
        auto future_poolFuncDealloc = std::async(std::launch::deferred, []() -> uintptr_t { return 0; });
        //auto future_poolFuncAlloc = std::async([&]() {return memorySections.findInMemoryPattern("", ""); });
        //auto future_poolFuncDealloc = std::async([&]() {return memorySections.findInMemoryPattern("\x56\x53\x83\xec\x00\x8b\x44\x24\x00\x8b\x74\x24\x00\x85\xc0\x0f\x84\x00\x00\x00\x00\x8b\x18\x8b\x0b\x85\xc9\x0f\x85\x00\x00\x00\x00\x8b\x53\x00\x89\x10\x89\x43\x00\x89\x58\x00\x83\x6b\x00\x00\x0f\x94\xc0\x85\xd2\x0f\x84\x00\x00\x00\x00\x84\xc0\x74\x00\x8b\x43\x00\x8b\x53\x00\x89\x10\x8b\x53\x00\x89\x42\x00\xc7\x43\x00\x00\x00\x00\x00\x83\x6e\x00\x00\x8b\x56\x00\x8d\x43\x00\x89\x02\x89\x53\x00\x8d\x56\x00\x89\x53\x00\x83\x46\x00\x00\x89\x46", "xxxx?xxx?xxx?xxxx????xxxxxxxx????xx?xxxx?xx?xx??xxxxxxx????xxx?xx?xx?xxxx?xx?xx?????xx??xx?xx?xxxx?xx?xx?xx??xx"); });
#else
        auto future_poolFuncAlloc = std::async([&]() { return memorySections.findInMemoryPattern("\x56\x8B\xF1\xFF\x46\x38\x8B\x46\x04\x3B\xC6\x74\x09\x85\xC0\x74\x05\x83\xC0\xF0\x75\x26\x8B\x4E\x10\x8D\x46\x0C\x3B\xC8\x74\x0B\x85\xC9\x74\x07\x8D\x41\xF0\x85\xC0\x75\x11", "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"); });
        auto future_poolFuncDealloc = std::async([&]() { return memorySections.findInMemoryPattern("\x8B\x44\x24\x04\x85\xC0\x74\x09\x89\x44\x24\x04\xE9", "xxxxxxxxxxxxx"); });
#endif

#endif

        return {std::move(future_poolFuncAlloc), std::move(future_poolFuncDealloc)};
    }

    //This can be used to detect game version in case we already fix something for next release
    // Returns MAJOR, MINOR, BUILD
    static std::tuple<uint8_t, uint8_t, uint32_t> getGameVersion() {

#ifdef __linux__
        return {0, 0, 0};
#else
        //Shamelessly copied from Dedmen's Hack :3
        CHAR fileName[_MAX_PATH];
        DWORD size = GetModuleFileName(nullptr, fileName, _MAX_PATH);
        fileName[size] = NULL;
        DWORD handle = 0;
        size = GetFileVersionInfoSize(fileName, &handle);
        BYTE* versionInfo = new BYTE[size];
        if (!GetFileVersionInfo(fileName, handle, size, versionInfo)) {
            delete[] versionInfo;
        }
        UINT len = 0;
        VS_FIXEDFILEINFO* vsfi = nullptr;
        VerQueryValue(versionInfo, "\\", reinterpret_cast<void**>(&vsfi), &len);
        short version = HIWORD(vsfi->dwFileVersionLS);   //131
        short version1 = LOWORD(vsfi->dwFileVersionLS);  //646
        short version2 = HIWORD(vsfi->dwFileVersionMS);  // 1
        short version3 = LOWORD(vsfi->dwFileVersionMS);  // 48
        delete[] versionInfo;


        return {static_cast<uint8_t>(version2), static_cast<uint8_t>(version3), static_cast<uint32_t>(version)*1000 + version1};
#endif
    }

#if _WIN64 || __X86_64__
    #pragma region Pooled block allocator
    //! Newer engine builds allocate game_data types from a single pooled block allocator
    //! instead of per-type pools. Detection is by code scan only - no type-descriptor
    //! string may be relied on.

    //! Category tags of the game_data family (278..318, 379..400) - disjoint from the
    //! engine's other pool families, so a tag in these ranges identifies pooled game_data code.
    constexpr bool sba_category_is_game_data(uint32_t cat) {
        return (cat >= 278 && cat <= 318) || (cat >= 379 && cat <= 400);
    }

    //! Fallback category per intercept type, used when a create function yields none.
    int sba_fallback_category(types::game_data_type type) {
        using T = types::game_data_type;
        switch (type) {
        case T::ARRAY: return 278;
        case T::BOOL: return 279;
        case T::CODE: return 280;
        case T::CONFIG: return 281;
        case T::CONTROL: return 282;
        case T::DIARY_RECORD: return 283;
        case T::DISPLAY: return 284;
        case T::GROUP: return 288;
        case T::HASHMAP: return 289;
        case T::NAMESPACE: return 292;
        case T::NaN: return 293;
        case T::NOTHING: return 295;
        case T::OBJECT: return 296;
        case T::SCALAR: return 297;
        case T::SCRIPT: return 298;
        case T::SIDE: return 299;
        case T::STRING: return 300;
        case T::SUBGROUP: return 301;
        case T::TARGET: return 303;
        case T::TASK: return 304;
        case T::TEAM_MEMBER: return 305;
        case T::TEXT: return 306;
        case T::LOCATION: return 380;
        case T::NetObject: return 381;
        default: return 0; //ANY & friends have no pool category
        }
    }

    struct sba_pool_info {
        //! Scanned pool code found - this is a pooled-allocator engine
        bool detected{false};
        //! Discovery completed - instance usable, mirrors can be wired
        bool found{false};
        uintptr_t accessor{0};  //! pool accessor (function-local static)
        uintptr_t instance{0};  //! live pool instance
        int categories[static_cast<size_t>(types::game_data_type::end)]{};
    };

    //! Loader-owned handles wired into _poolAllocs in pooled-allocator mode - the shims
    //! below recover the type from the handle pointer.
    rv_pool_allocator sba_pool_mirrors[static_cast<size_t>(types::game_data_type::end)];

    struct sba_pool_meta_entry {
        int category{0};
        size_t element_size{0};
    };
    sba_pool_meta_entry sba_pool_meta[static_cast<size_t>(types::game_data_type::end)];
    uintptr_t sba_instance{0};

    //! The scan accepts call targets that read the TLS index (gs:[58h]) near the top.
    bool sba_is_magic_static_accessor(uintptr_t fn) {
        static constexpr char shape[] = "\x65\x48\x8B\x04\x25\x58\x00\x00\x00";
        const auto bytes = reinterpret_cast<const char*>(fn);
        for (int i = 0; i < 0x50; i++)
            if (std::memcmp(bytes + i, shape, sizeof(shape) - 1) == 0)
                return true;
        return false;
    }

    struct sba_scan_hit {
        uintptr_t accessor{0};
        int category{0};
    };

    //! Scan one function for the inlined pooled operator new the compiler generates:
    //!   call <pool accessor>   ; may lazily create the pool
    //!   mov  r8d, <category>   ; 41 B8 imm32
    //! The accessor call always precedes its category setup, so the nearest preceding
    //! TLS-shaped E8 of a category constant is the accessor.
    sba_scan_hit sba_scan_function(uintptr_t fn, const MemorySections& sections) {
        sba_scan_hit hit;
        constexpr size_t window = 0x400; //deepest observed inlined operator new: +0x22e
        const auto code = reinterpret_cast<const uint8_t*>(fn);
        for (size_t i = 0; i + 6 <= window; i++) {
            if (code[i] != 0x41 || code[i + 1] != 0xB8) continue;
            uint32_t cat = 0;
            std::memcpy(&cat, code + i + 2, sizeof(cat));
            if (!sba_category_is_game_data(cat)) continue;
            for (size_t back = 1; back <= 0x100 && i >= back; back++) {
                const size_t j = i - back;
                if (code[j] != 0xE8) continue;
                int32_t rel = 0;
                std::memcpy(&rel, code + j + 1, sizeof(rel));
                const uintptr_t target = fn + j + 5 + rel;
                if (!sections.IsInAnySection(target)) continue;
                if (sba_is_magic_static_accessor(target)) {
                    hit.accessor = target;
                    hit.category = static_cast<int>(cat);
                    return hit;
                }
            }
        }
        return hit;
    }

    //! SEH-guarded: a misidentified target must fail discovery, not crash the loader.
    //! Safe once the engine is loaded - the accessor lazily creates the pool, thread-safe.
    uintptr_t sba_call_accessor(uintptr_t accessor) {
        typedef void* (*accessor_fn)();
        __try {
            return reinterpret_cast<uintptr_t>(reinterpret_cast<accessor_fn>(accessor)());
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
    }

    //! Element size per game_data type. Clients pass an element count (the per-type engine
    //! pools ignore it); the pooled allocator sizes blocks by bytes.
    size_t sba_element_size(types::game_data_type type) {
        switch (type) {
        case types::game_data_type::ARRAY: return sizeof(game_data_array);
        case types::game_data_type::HASHMAP: return sizeof(game_data_hashmap);
        case types::game_data_type::SCALAR: return sizeof(game_data_number);
        case types::game_data_type::BOOL: return sizeof(game_data_bool);
        case types::game_data_type::STRING: return sizeof(game_data_string);
        case types::game_data_type::CODE: return sizeof(game_data_code);
        default: return 0;
        }
    }

    //! Routing shims installed as poolFuncAlloc/poolFuncDealloc in pooled-allocator mode.
    //! Clients call through these function pointers with the _poolAllocs handle as this;
    //! the type is recovered from the handle, so client binaries need no pooling knowledge.
    size_t sba_shim_index(const rv_pool_allocator* self) {
        const auto idx = (reinterpret_cast<uintptr_t>(self) - reinterpret_cast<uintptr_t>(sba_pool_mirrors))
            / sizeof(rv_pool_allocator);
        return idx < static_cast<size_t>(types::game_data_type::end) ? idx : static_cast<size_t>(types::game_data_type::end);
    }

    void* __fastcall sba_shim_alloc(rv_pool_allocator* self, size_t /*count*/) {
        const auto idx = sba_shim_index(self);
        if (idx >= static_cast<size_t>(types::game_data_type::end))
            return nullptr;
        const auto& meta = sba_pool_meta[idx];
        if (!meta.category || !meta.element_size || !sba_instance)
            return nullptr;
        const auto vtable = *reinterpret_cast<uintptr_t**>(sba_instance);
        typedef void* (__fastcall* alloc_fn)(uintptr_t, size_t, uint32_t);
        return reinterpret_cast<alloc_fn>(vtable[1])(sba_instance, meta.element_size, static_cast<uint32_t>(meta.category));
    }

    void __fastcall sba_shim_free(rv_pool_allocator* self, void* ptr) {
        if (!ptr) return; //the pool's Free does not accept null
        const auto idx = sba_shim_index(self);
        if (idx >= static_cast<size_t>(types::game_data_type::end))
            return;
        const auto& meta = sba_pool_meta[idx];
        if (!meta.category || !sba_instance)
            return;
        const auto vtable = *reinterpret_cast<uintptr_t**>(sba_instance);
        typedef void (__fastcall* free_fn)(uintptr_t, void*, uint32_t);
        reinterpret_cast<free_fn>(vtable[2])(sba_instance, ptr, static_cast<uint32_t>(meta.category));
    }

    sba_pool_info discover_sba_game_data_pool(const MemorySections& sections, game_state* gameState) {
        sba_pool_info info;
        //Pooled types inline their operator new into the create functions: scan for
        //accessor+category pairs, the accessor all pooled types share wins the votes.
        //rv_array's const begin() does not null-check _data - guard the empty case.
        if (gameState->get_script_types().empty())
            return info;
        std::vector<std::pair<uintptr_t, int>> votes;
        uintptr_t accessor = 0;
        int bestVotes = 0;
        for (auto& entry : gameState->get_script_types()) {
            if (!entry || !entry->_createFunction) continue;
            const auto hit = sba_scan_function(reinterpret_cast<uintptr_t>(entry->_createFunction), sections);
            if (!hit.accessor) continue;
            int myVotes = 0;
            for (auto& v : votes) {
                if (v.first != hit.accessor) continue;
                v.second++;
                myVotes = v.second;
            }
            if (!myVotes) {
                votes.emplace_back(hit.accessor, 1);
                myVotes = 1;
            }
            if (myVotes > bestVotes) {
                bestVotes = myVotes;
                accessor = hit.accessor;
            }
            if (hit.category) {
                const auto type = types::__internal::game_datatype_from_string(entry->_name);
                const auto idx = static_cast<size_t>(type);
                if (type != types::game_data_type::end && !info.categories[idx])
                    info.categories[idx] = hit.category;
            }
        }
        if (!accessor)
            return info; //older engine (or a pooled-allocator engine the scan missed - see caller)
        info.detected = true;
        info.accessor = accessor;

        info.instance = sba_call_accessor(accessor);
        if (!info.instance) {
            LOG(ERROR, "Loader: pool accessor {:x} returned no instance", accessor);
            return info;
        }
        //The instance is heap allocated; its vtable and the Alloc/Free slots must be in the image.
        const auto vtable = *reinterpret_cast<uintptr_t**>(info.instance);
        if (!vtable || !sections.IsInAnySection(reinterpret_cast<uintptr_t>(vtable))
            || !sections.IsInAnySection(vtable[1]) || !sections.IsInAnySection(vtable[2])) {
            LOG(ERROR, "Loader: pool instance {:x} failed vtable validation (vtable {:x})", info.instance, reinterpret_cast<uintptr_t>(vtable));
            info.instance = 0;
            return info;
        }

        for (auto& entry : gameState->get_script_types()) {
            if (!entry) continue;
            const auto type = types::__internal::game_datatype_from_string(entry->_name);
            const auto idx = static_cast<size_t>(type);
            if (type != types::game_data_type::end && !info.categories[idx])
                info.categories[idx] = sba_fallback_category(type);
        }

        if (bestVotes < 2)
            LOG(WARNING, "Loader: pool accessor consensus is weak ({} vote(s))", bestVotes);
        LOG(INFO, "Loader: pooled block allocator - accessor {:x}, instance {:x}, vtable {:x}",
            accessor, info.instance, reinterpret_cast<uintptr_t>(vtable));
        info.found = true;
        return info;
    }
    #pragma endregion
#endif


    bool loader::do_function_walk(uintptr_t state_addr_) {
        game_state_ptr = reinterpret_cast<game_state*>(state_addr_);
        DEBUG_PTR(game_state_ptr);

        // default constructor chosen by platform
        MemorySections memorySections;

        //Start them async before doing the other stuff so they are done when we are done parsing the script functions
        auto future_allocatorVtablePtr = startAllocatorSearch(memorySections);



        //auto future_unary_construct =std::async([&]() {return memorySections.findInMemoryPattern("\x51\x8b\x44\x24\x00\x53\x55\x56\x33\xf6\x89\x74\x24\x00\x57\x8b\xf9\x8d\x5e\x00\x85\xc0\x74\x00\x50\xe8\x00\x00\x00\x00\x8b\xf0\x83\xc4\x00\x85\xf6\x74\x00\x8b\xc3\xf0\x0f\xc1\x06\x89\x74\x24\x00\x85\xf6\x74\x00\x8b\xc3\xf0\x0f\xc1\x06", "xxxx?xxxxxxxx?xxxxx?xxx?xx????xxxx?xxx?xxxxxxxxx?xxx?xxxxxx"); });

        //auto future_operator_construct = std::async([&]() {return memorySections.findInMemoryPattern("\x51\x8b\x44\x24\x00\x53\x55\x56\x33\xf6\x89\x74\x24\x00\x57\x8b\xf9\x8d\x5e\x00\x85\xc0\x74\x00\x50\xe8\x00\x00\x00\x00\x8b\xf0\x83\xc4\x00\x85\xf6\x74\x00\x8b\xc3\xf0\x0f\xc1\x06\x89\x74\x24\x00\x85\xf6\x74\x00\x8b\xc3\xf0\x0f\xc1\x06\x6a\x00\x8d\x4f\x00\x89\x37\xe8\x00\x00\x00\x00\x83\xcd\x00\x85\xf6\x74\x00\x8b\xc5\xf0\x0f\xc1\x06\x48\x75\x00\x8b\x0d\x00\x00\x00\x00\x56\x8b\x01\xff\x50\x00\xc7\x44\x24\x00\x00\x00\x00\x00\x8b\x0f\x8b\x44\x24\x00\x89\x47\x00\x85\xc9\x74\x00\x8b\xc3\xf0\x0f\xc1\x01\x8b\x44\x24\x00\x89\x4f\x00\x89\x47\x00\x8b\x44\x24\x00\xc7\x47\x00\x00\x00\x00\x00\xc7\x47\x00\x00\x00\x00\x00\x85\xc0\x74\x00\x50\xe8\x00\x00\x00\x00\x8b\x57\x00\x83\xc4\x00\x85\xc0\x74\x00\x8b\xcb\xf0\x0f\xc1\x08", "xxxx?xxxxxxxx?xxxxx?xxx?xx????xxxx?xxx?xxxxxxxxx?xxx?xxxxxxx?xx?xxx????xx?xxx?xxxxxxxx?xx????xxxxx?xxx?????xxxxx?xx?xxx?xxxxxxxxx?xx?xx?xxx?xx?????xx?????xxx?xx????xx?xx?xxx?xxxxxx"); });

        //make sure insert patterns are long enough. they have to include the offset after the target of the first jmp instruction
        //auto future_operator_insert = std::async([&]() {return memorySections.findInMemoryPattern("\x81\xec\x00\x00\x00\x00\x53\x56\x8b\xb4\x24\x00\x00\x00\x00\x8b\xd9\x57\x56\x8d\x4c\x24\x00\xe8\x00\x00\x00\x00\x8b\x46\x00\x85\xc0\x74\x00\x83\xc0\x00\xeb\x00\xb8\x00\x00\x00\x00\x83\xc3\x18", "xx????xxxxx????xxxxxxx?x????xx?xxx?xx?x?x????xxx"); });
        //auto future_unary_insert = std::async([&]() {return memorySections.findInMemoryPattern("\x81\xec\x00\x00\x00\x00\x53\x56\x8b\xb4\x24\x00\x00\x00\x00\x8b\xd9\x57\x56\x8d\x4c\x24\x00\xe8\x00\x00\x00\x00\x8b\x46\x00\x85\xc0\x74\x00\x83\xc0\x00\xeb\x00\xb8\x00\x00\x00\x00\x83\xc3\x0C", "xx????xxxxx????xxxxxxx?x????xx?xxx?xx?x?x????xxx"); });

        //#TODO these patternfinds can be replaced by taking the alloc function out of any Types createFunction. and the dealloc function is right next to it asm wise

        auto [future_poolFuncAlloc, future_poolFuncDealloc] = startPoolAllocatorSearch(memorySections);
    

    #if _WIN32 && !_WIN64
        //via profile context "scrpt"
        auto future_evaluateScript = std::async([&]() {
            //profiling branch
            auto patternFindLoc = memorySections.findInMemoryPattern(
                "\xA1\x00\x00\x00\x00\x81\xEC\x00\x00\x00\x00\x53\x55\x56\x57\x8B\xF9\xA8\x01\x75\x1C\x83\xC8\x01\xC7\x05\x00\x00\x00\x00\x00\x00\x00\x00\xA3\x00\x00\x00\x00\xC7\x05\x00\x00\x00\x00\x00\x00\x00\x00\x80\x3D\x00\x00\x00\x00\x00\x75\x49\xE8\x00\x00\x00\x00\x50\x68\x00\x00\x00\x00\x68\x00\x00\x00\x00\xB9\x00\x00\x00\x00\xC7\x05\x00\x00\x00\x00\x00\x00\x00\x00\xC7\x05\x00\x00\x00\x00\x00\x00\x00\x00\xC7\x05\x00\x00\x00\x00\x00\x00\x00\x00\xA3\x00\x00\x00\x00\xE8\x00\x00\x00\x00\xA3\x00\x00\x00\x00\xC6\x05\x00\x00\x00\x00\x00\xB9\x00\x00\x00\x00\xE8\x00\x00\x00\x00\x0F\xB6\xC0\x8D\x4C\x24\x1C\x50\x68\x00\x00\x00\x00\xE8\x00\x00\x00\x00\x8B\xB4\x24\x00\x00\x00\x00\x83\xCB\xFF\x80\x3D\x00\x00\x00\x00\x00\xBD\x00\x00\x00\x00\x74\x68\x51\x8B\x0E\x8B\xD4\x85\xC9\x74\x06\x8B\xC5\xF0\x0F\xC1\x01\x8D\x44\x24\x18\x89\x0A\x50",
                "x????xx????xxxxxxxxxxxxxxx????????x????xx????????xx?????xxx????xx????x????x????xx????????xx????????xx????????x????x????x????xx?????x????x????xxxxxxxxx????x????xxx????xxxxx?????x????xxxxxxxxxxxxxxxxxxxxxxxx");

            if (!patternFindLoc) //non-prof
                patternFindLoc = memorySections.findInMemoryPattern(
                    "\x8b\x44\x24\x00\x81\xec\x00\x00\x00\x00\x8b\x00\x53\x55\x56\x57\x8b\xf9\x85\xc0\x74\x00\x80\x78\x00\x00\x75\x00\x8b\x8c\x24\x00\x00\x00\x00\x8b\x09\x85\xc9\x0f\x84\x00\x00\x00\x00\x83\x79\x00\x00\x0f\x84\x00\x00\x00\x00\x83\xbc\x24\x00\x00\x00\x00\x00\x75\x00\x80\xbf\x00\x00\x00\x00\x00\x74\x00\xc7\x84\x24\x00\x00\x00\x00\x00\x00\x00\x00\xeb\x00\x85\xc0\x74\x00\x83\xc0\x00\xeb\x00\xb8\x00\x00\x00\x00\x50\x68\x00\x00\x00\x00\xe8\x00\x00\x00\x00\x83\xc4\x00\x8b\x87\x00\x00\x00\x00\x83\xcd\x00\xc7\x40\x00\x00\x00\x00\x00\x8d\x44\x24\x00\x8b\xb7\x00\x00\x00\x00\x83\xc6\x00\x3b\xf0\x74\x00\x8b\x16\x85\xd2\x74\x00\x8b\xc5\xf0\x0f\xc1\x02\x48\x75\x00\x8b\x0d\x00\x00\x00\x00\x52\x8b\x01\xff\x50\x00\xc7\x06\x00\x00\x00\x00\x6a\x00\x8d\x4c\x24\x00\xe8\x00\x00\x00\x00\x8b\xb7\x00\x00\x00\x00\x8b\xce\xe8\x00\x00\x00\x00\x8b\xce\x8a\xd8\xe8\x00\x00\x00\x00\x8b\x94\x24\x00\x00\x00\x00\x89\x84\x24\x00\x00\x00\x00\x35\x00\x00\x00\x00\x8b\xc8\x88\x9c\x24\x00\x00\x00\x00\xd1\xf9\xbb\x00\x00\x00\x00\x2b\xc1\x89\x8c\x24",
                    "xxx?xx????xxxxxxxxxxx?xx??x?xxx????xxxxxx????xx??xx????xxx?????x?xx?????x?xxx????????x?xxx?xx?x?x????xx????x????xx?xx????xx?xx?????xxx?xx????xx?xxx?xxxxx?xxxxxxxx?xx????xxxxx?xx????x?xxx?x????xx????xxx????xxxxx????xxx????xxx????x????xxxxx????xxx????xxxxx");

            return patternFindLoc;
        });
        //Checked on prof/non-prof
        auto future_varSetLocal = std::async([&]() {
            auto patternFindLoc = memorySections.findInMemoryPattern(
                "\x51\x56\x57\x8B\x7C\x24\x10\x8B\xF1\x85\xFF\x0F\x84\x00\x00\x00\x00\x80\x3F\x00\x0F\x84\x00\x00\x00\x00\x57\xC7\x44\x24\x00\x00\x00\x00\x00\xE8\x00\x00\x00\x00\x8B\x54\x24\x14\x83\xC4\x04\x85\xC0\x74\x09\xB9\x00\x00\x00\x00\xF0\x0F\xC1\x08\x53\x83\xCB\xFF\x89\x44\x24\x14\x85\xD2\x74\x15\x8B\xC3\xF0\x0F\xC1\x02\x48\x75\x0C\x8B\x0D\x00\x00\x00\x00\x52\x8B\x01\xFF\x50\x0C\x8D\x4C\x24\x14\xE8\x00\x00\x00\x00\x80\x7C\x24\x00\x00\x75\x12\x80\x3F\x5F\x74\x0D\x6A\x05\x56\xE8\x00\x00\x00\x00\x83\xC4\x08\xEB\x56",
                "xxxxxxxxxxxxx????xxxxx????xxxx?????x????xxxxxxxxxxxx????xxxxxxxxxxxxxxxxxxxxxxxxxxx????xxxxxxxxxxx????xxx??xxxxxxxxxxx????xxxxx");

            return patternFindLoc;
        });
    #elif _WIN32 && _WIN64
        //via profile context "scrpt"
        auto future_evaluateScript = std::async([&]() {
            //profiling branch missing for x64
            auto patternFindLoc = memorySections.findInMemoryPattern(
                "\x48\x89\x5C\x24\x00\x4C\x89\x4C\x24\x00\x55\x56\x57\x41\x54\x41\x55\x41\x56\x41\x57\x48\x8D\xAC\x24\x00\x00\x00\x00\x48\x81\xEC\x00\x00\x00\x00\x8B\x05\x00\x00\x00\x00\x83\xCE\xFF\x49\x8B\xD9\x4D\x8B\xE8\x4C\x8B\xF2\x4C\x8B\xF9\xA8\x01\x75\x1A\x83\xC8\x01\x48\xC7\x05\x00\x00\x00\x00\x00\x00\x00\x00\x89\x35\x00\x00\x00\x00\x89\x05\x00\x00\x00\x00\x80\x3D\x00\x00\x00\x00\x00\x4C\x8D\x25\x00\x00\x00\x00\x75\x46\xE8\x00\x00\x00\x00\x48\x8D\x15\x00\x00\x00\x00\x4C\x8D\x05\x00\x00\x00\x00\x49\x8B\xCC\x44\x8B\xC8\x4C\x89\x25\x00\x00\x00\x00\x48\x89\x15\x00\x00\x00\x00\x4C\x89\x05\x00\x00\x00\x00\x89\x05\x00\x00\x00\x00\xE8\x00\x00\x00\x00\xC6\x05\x00\x00\x00\x00\x00\x89\x05\x00\x00\x00\x00\x48\x8D\x3D\x00\x00\x00\x00\x48\x8B\xCF\xE8\x00\x00\x00\x00\x48\x89\x7C\x24\x00\x33\xFF\x83\x3D\x00\x00\x00\x00\x00\x48\x89\x7C\x24\x00\x88\x44\x24\x40\x74\x45\x40\x38\x3D\x00\x00\x00\x00\x75\x12\x84\xC0\x74\x38\xFF\x15\x00\x00\x00\x00\x39\x05\x00\x00\x00\x00\x75\x2A",
                "xxxx?xxxx?xxxxxxxxxxxxxxx????xxx????xx????xxxxxxxxxxxxxxxxxxxxxxxxx????????xx????xx????xx?????xxx????xxx????xxx????xxx????xxxxxxxxx????xxx????xxx????xx????x????xx?????xx????xxx????xxxx????xxxx?xxxx?????xxxx?xxxxxxxxx????xxxxxxxx????xx????xx");

            if (!patternFindLoc) //non-prof
                patternFindLoc = memorySections.findInMemoryPattern(
                    "\x4C\x89\x4C\x24\x00\x4C\x89\x44\x24\x00\x55\x56\x41\x56\x41\x57\x48\x8D\xAC\x24\x00\x00\x00\x00\x48\x81\xEC\x00\x00\x00\x00\x49\x8B\x00\x48\x8B\xF2\x4C\x8B\xF1\x48\x85\xC0\x74\x06\x80\x78\x10\x00\x75\x16\x49\x8B\x09\x48\x85\xC9\x0F\x84\x00\x00\x00\x00\x83\x79\x08\x00\x0F\x84\x00\x00\x00\x00\x48\x89\x9C\x24\x00\x00\x00\x00\x48\x89\xBC\x24\x00\x00\x00\x00\x4C\x89\xA4\x24\x00\x00\x00\x00\x4C\x89\xAC\x24\x00\x00\x00\x00\x4C\x8B\xAD\x00\x00\x00\x00\x4D\x85\xED\x75\x2E\x45\x38\xAE\x00\x00\x00\x00\x74\x09\x4C\x8D\x2D\x00\x00\x00\x00\xEB\x1C\x48\x8D\x50\x10\x48\x85\xC0\x75\x07\x48\x8D\x15\x00\x00\x00\x00",
                    "xxxx?xxxx?xxxxxxxxxx????xxx????xxxxxxxxxxxxxxxxxxxxxxxxxxxx????xxxxxx????xxxx????xxxx????xxxx????xxxx????xxx????xxxxxxxx????xxxxx????xxxxxxxxxxxxxx????");

            if (!patternFindLoc) //non-prof, newer build (reordered prologue and early-out path)
                patternFindLoc = memorySections.findInMemoryPattern(
                    "\x4C\x89\x4C\x24\x00\x4C\x89\x44\x24\x00\x55\x56\x41\x56\x41\x57\x48\x8D\xAC\x24\x00\x00\x00\x00\x48\x81\xEC\x00\x00\x00\x00\x4C\x8B\xF1\x48\x8B\xF2\x49\x8B\x08\x48\x8D\x41\x00\x48\x85\xC9\x74\x00\x80\x38\x00\x75\x00\x41\x83\x79\x00\x00\x75\x00\x48\x8D\x05\x00\x00\x00\x00\x45\x33\xFF\x48\x89\x02\x48\x8B\xC6\x4C\x89\x7A\x00\x48\x81\xC4\x00\x00\x00\x00\x41\x5F\x41\x5E\x5E\x5D\xC3\x48\x89\x9C\x24\x00\x00\x00\x00\x48\x89\xBC\x24\x00\x00\x00\x00\x4C\x89\xA4\x24\x00\x00\x00\x00\x4C\x89\xAC\x24\x00\x00\x00\x00\x4C\x8B\xAD\x00\x00\x00\x00\x4D\x85\xED\x75\x00\x45\x38\xAE\x00\x00\x00\x00\x74\x09\x4C\x8D\x2D\x00\x00\x00\x00",
                    "xxxx?xxxx?xxxxxxxxxx????xxx????xxxxxxxxxxxx?xxxx?xxxx?xxx?xx?xxx????xxxxxxxxxxxx?xxx????xxxxxxxxxxx????xxxx????xxxx????xxxx????xxx????xxxx?xxx????xxxxx????");

            if (!patternFindLoc) //profiling 154258 (reordered prologue and early-out path)
                patternFindLoc = memorySections.findInMemoryPattern(
                    "\x4C\x89\x4C\x24\x00\x4C\x89\x44\x24\x00\x55\x56\x41\x56\x41\x57\x48\x8D\xAC\x24\x00\x00\x00\x00\x48\x81\xEC\x00\x00\x00\x00\x48\x8B\xF1\x4C\x8B\xF2\x49\x8B\x08\x48\x8D\x41\x00\x48\x85\xC9\x74\x00\x80\x38\x00\x75\x00\x41\x83\x79\x00\x00\x75\x00\x48\x8D\x05\x00\x00\x00\x00\x45\x33\xFF\x48\x89\x02\x49\x8B\xC6\x4C\x89\x7A\x00\x48\x81\xC4\x00\x00\x00\x00\x41\x5F\x41\x5E\x5E\x5D\xC3\x48\x89\x9C\x24\x00\x00\x00\x00\x45\x33\xFF\x48\x89\xBC\x24\x00\x00\x00\x00\x4C\x89\xA4\x24\x00\x00\x00\x00\x4C\x89\xAC\x24\x00\x00\x00\x00\x4C\x8B\xAD\x00\x00\x00\x00\x4D\x85\xED\x0F\x85\x00\x00\x00\x00\x44\x38\xBE\x00\x00\x00\x00\x74\x00",
                    "xxxx?xxxx?xxxxxxxxxx????xxx????xxxxxxxxxxxx?xxxx?xxxx?xxx?xx?xxx????xxxxxxxxxxxx?xxx????xxxxxxxxxxx????xxxxxxx????xxxx????xxxx????xxx????xxxxx????xxx????x?");

            return patternFindLoc;
        });
        //Checked on prof/non-prof
        auto future_varSetLocal = std::async([&]() {
            const auto patternFindLoc = memorySections.findInMemoryPattern(
                "\x48\x89\x6C\x24\x00\x56\x57\x41\x56\x48\x83\xEC\x30\x41\x0F\xB6\xE9\x4D\x8B\xF0\x48\x8B\xF2\x48\x8B\xF9\x48\x85\xD2\x0F\x84\x00\x00\x00\x00\x80\x3A\x00\x0F\x84\x00\x00\x00\x00\x48\x8B\xCA\x48\x89\x5C\x24\x00\x48\xC7\x44\x24\x00\x00\x00\x00\x00\xE8\x00\x00\x00\x00\x48\x8B\x54\x24\x00\x48\x85\xC0\x74\x03\xF0\xFF\x00\x48\x89\x44\x24\x00\x48\x85\xD2\x74\x17\xF0\xFF\x0A\x75\x0D\x48\x8B\x0D\x00\x00\x00\x00\x48\x8B\x01\xFF\x50\x18\x48\x8B\x44\x24\x00\x48\x85\xC0\x74\x6E\x48\x8D\x48\x10\xE8\x00\x00\x00\x00\x84\xC0\x48\x8B\x44\x24\x00\x75\x5C\x48\x85\xC0\x74\x57\x8B\x08\x83\xF9\x01\x7E\x37\x48\x8B\x4C\x24\x00\x48\x83\xC1\x10\xE8\x00\x00\x00\x00\x48\x8B\x54\x24\x00\x48\x85\xC0\x74\x03\xF0\xFF\x00\x48\x89\x44\x24\x00\x48\x85\xD2\x74\x17\xF0\xFF\x0A\x75\x0D\x48\x8B\x0D\x00\x00\x00\x00\x48\x8B\x01\xFF\x50\x18\x48\x8B\x44\x24\x00\x48\x85\xC0\x74\x0F\x48\x8D\x4C\x24\x00\xE8\x00\x00\x00\x00\x48\x8B\x44\x24\x00\x80\x7C\x24\x00\x00\x75\x14\x80\x3E\x5F\x74\x0F\xBA\x00\x00\x00\x00\x48\x8B\xCF\xE8\x00\x00\x00\x00\xEB\x58",
                "xxxx?xxxxxxxxxxxxxxxxxxxxxxxxxx????xxxxx????xxxxxxx?xxxx?????x????xxxx?xxxxxxxxxxxx?xxxxxxxxxxxxx????xxxxxxxxxx?xxxxxxxxxx????xxxxxx?xxxxxxxxxxxxxxxxxx?xxxxx????xxxx?xxxxxxxxxxxx?xxxxxxxxxxxxx????xxxxxxxxxx?xxxxxxxxx?x????xxxx?xxx??xxxxxxxx????xxxx????xx");

            return patternFindLoc;
        });
    #endif

        //We need the allocator before we run the command scanning because the logging calls need r_string allocations

        uintptr_t allocatorVtablePtr = future_allocatorVtablePtr.get();
        DEBUG_PTR(allocatorVtablePtr);
#ifdef __linux__
        if (!allocatorVtablePtr) {
            LOG(ERROR, "Loader failed to locate 12MemFunctions vtable");
            return false;
        }
        const char* test = getRTTIName((uintptr_t)(&allocatorVtablePtr));
        if (strlen(test) == 0 || strcmp(test, "12MemFunctions") != 0) {
            LOG(ERROR, "Loader failed RTTI verification on main allocator (got '{}')", test);
            return false;
        }
        assert(strcmp(test, "12MemFunctions") == 0);
#else
        const char* test = getRTTIName((uintptr_t)(&allocatorVtablePtr));
        constexpr bool vc143Allocator = true;
        if (strlen(test) == 0 || strcmp(test, ".?AVMemTableFunctions@@") != 0) {
            LOG(ERROR, "Loader failed on main allocator");
            return false;
        }

        // Okey we have pointer to vtable, but we want pointer to class instance, find it

        allocatorVtablePtr = memorySections.findInMemory(reinterpret_cast<char*>(&allocatorVtablePtr), sizeof(uintptr_t));

        test = getRTTIName(allocatorVtablePtr);
        if (strlen(test) == 0 || strcmp(test, ".?AVMemTableFunctions@@") != 0) {
            LOG(ERROR, "Loader failed on main allocator");
            return false;
        }

        assert(strcmp(test, ".?AVMemTableFunctions@@") == 0);
#endif
        _allocator.genericAllocBase = allocatorVtablePtr;

        auto [vMajor, vMinor, vBuild] = getGameVersion();

        DoCommandScanBase(*this, game_state_ptr);

#if _WIN64 || __X86_64__
        //Pooled-allocator mode: the shims below take over poolFuncAlloc/poolFuncDealloc.
        const auto sba = discover_sba_game_data_pool(memorySections, game_state_ptr);
        if (sba.detected && !sba.found) {
            LOG(ERROR, "Loader failed on the pooled block allocator");
            return false;
        }
        if (sba.found)
            sba_instance = sba.instance;
        else if (vBuild >= 154253)
            //Pool-era engine without findable pool code: warn instead of misrouting silently.
            LOG(WARNING, "Loader: engine build {} is at/after the pool allocator switch but no pool code found - legacy per-type routing may be wrong", vBuild);
#endif

        //GameData pool allocators
        for (auto& entry : game_state_ptr->_scriptTypes) {
            if (!entry->_createFunction) continue; //Some types don't have create functions. Example: VECTOR.
        #if _WIN64 || __X86_64__
            uintptr_t poolAlloc = 0;
            if (sba.found) {
                const auto type = types::__internal::game_datatype_from_string(entry->_name);
                if (type != types::game_data_type::end) {
                    auto& meta = sba_pool_meta[static_cast<size_t>(type)];
                    meta.category = sba.categories[static_cast<size_t>(type)];
                    meta.element_size = sba_element_size(type);
                    poolAlloc = reinterpret_cast<uintptr_t>(&sba_pool_mirrors[static_cast<size_t>(type)]);
                }
            } else {
                auto baseOffset = 0x7;

                if (vc143Allocator)
                {
                    if (entry->_name == "HASHMAP"sv)
                        baseOffset = 0xAA;
                    else
                        baseOffset = 0xC;
                }
                else
                {
                    if (entry->_name == "CODE"sv)
                        baseOffset += 2;
                    else if (entry->_name == "HASHMAP"sv)
                        baseOffset = 0xA5;
                }

                const auto instructionPointer = reinterpret_cast<uintptr_t>(entry->_createFunction) + baseOffset + 0x4;
                const auto offset = *reinterpret_cast<uint32_t*>(reinterpret_cast<uintptr_t>(entry->_createFunction) + baseOffset);
                poolAlloc = /*reinterpret_cast<uintptr_t>*/(instructionPointer + offset);
            }
        #else
        #ifdef __linux__
            uintptr_t poolAlloc = 1;
        #else
            auto p1 = reinterpret_cast<uintptr_t*>(reinterpret_cast<uintptr_t>(entry->_createFunction) + 0x3);
            uintptr_t poolAlloc = *reinterpret_cast<uintptr_t*>(p1);
        #endif
        #endif
            LOG(INFO, "{} {}", entry->_localizedName, entry->_readableName);
            LOG(INFO, "Found Type operator: {} create@{:x} pool@{:x}", entry->_name, reinterpret_cast<uintptr_t>(entry->_createFunction), poolAlloc);
            //OutputDebugStringA(entry->_name.data());
            //OutputDebugStringA("\n");

            const auto type = types::__internal::game_datatype_from_string(entry->_name);
            if (poolAlloc && type != types::game_data_type::end) {
                _allocator._poolAllocs[static_cast<size_t>(type)] = reinterpret_cast<rv_pool_allocator*>(poolAlloc);
                _sqf_register_funcs._types[static_cast<size_t>(type)] = entry;
            }
        }

        _sqf_register_funcs._type_vtable = _binary_operators["arrayintersect"sv].front().op->get_arg1_type().get_vtable();
        sqf_script_type::type_def = _sqf_register_funcs._type_vtable;
        _sqf_register_funcs._compoundtype_vtable = _unary_operators["isnil"sv].front().op->get_arg_type().compound_type->get_vtable();

        _sqf_register_funcs._gameState = state_addr_;

    #ifndef __linux__
    #if _WIN64 || __X86_64__
        if (sba.found) {
            _allocator.poolFuncAlloc = reinterpret_cast<uintptr_t>(&sba_shim_alloc);
            _allocator.poolFuncDealloc = reinterpret_cast<uintptr_t>(&sba_shim_free);
        } else
    #endif
        {
            _allocator.poolFuncAlloc = future_poolFuncAlloc.get();
            _allocator.poolFuncDealloc = future_poolFuncDealloc.get();
        }
    #endif
        _allocator.gameState = game_state_ptr;

    #if _WIN32
        //via profile context "scrpt"
        evaluate_script_function = future_evaluateScript.get();
        varset_function = future_varSetLocal.get();

        if (evaluate_script_function) {
            _allocator.evaluate_func = [](const game_data_code& code, void* ns, const r_string& name) -> game_value {
                typedef game_value*(__thiscall *evaluate_func) (game_state* gs, game_value& ret, const r_string& code, void* instruction_list, void* context, void* ns, const r_string& name);

                const evaluate_func func = reinterpret_cast<evaluate_func>(loader::get().evaluate_script_function);
                

                struct contextType {
                    bool _local;
                    bool _nilerror;
                } c{ false, true };
                game_value ret;
                func(loader::get().game_state_ptr, ret, code.code_string, (void*) &code.instructions, &c, ns, name);
                return ret;
            };
        } else {
            LOG(WARNING, "evaluate_script_function not found");
        }

    #endif


    #ifndef __linux__
        const bool poolFuncMissing = !_allocator.poolFuncAlloc || !_allocator.poolFuncDealloc;
    #if _WIN64 || __X86_64__
        //Pooled-allocator builds have no per-type pool functions to find - allocation
        //routes through the pool instance instead (rv_pool_allocator).
        if (poolFuncMissing && !sba.found) {
    #else
        if (poolFuncMissing) {
    #endif
            LOG(ERROR, "Loader failed on pool allocator");
            return false;
        }
    #endif
        //#TODO check others

        return true;
    }

    const unary_map & loader::unary() const {
        return _unary_operators;
    }

    const binary_map & loader::binary() const {
        return _binary_operators;
    }

    const nular_map & loader::nular() const {
        return _nular_operators;
    }

    const types::__internal::allocatorInfo* loader::get_allocator() const {
        return &_allocator;
    }

    const intercept::sqf_register_functions& loader::get_register_sqf_info() const {
        return _sqf_register_funcs;
    }

    uintptr_t loader::find_game_state(uintptr_t stack_base) {
        auto checkValid = [](uintptr_t base) -> bool {
            const auto gs = reinterpret_cast<gamestate_partial*>(base);
            return is_valid_gamestate(gs);
        };

        //#ifdef __linux__
        //    uintptr_t game_state_addr = *reinterpret_cast<uintptr_t *>(stack_base + 0x264);
        //#else
        //    #if _WIN64 || __X86_64__
        //        uintptr_t game_state_addr = *reinterpret_cast<uintptr_t *>(stack_base + 0x160);
        //        if (checkValid(game_state_addr)) return game_state_addr;
        //        game_state_addr = *reinterpret_cast<uintptr_t *>(stack_base + 0x190); //Found in 1.76 profv7
        //    #else
        //        uintptr_t game_state_addr = *reinterpret_cast<uintptr_t *>(stack_base + 8);
        //    #endif
        //#endif
        //
        //    if (checkValid(game_state_addr)) return game_state_addr;

        for (uintptr_t i = 0; i < 0x400; i += sizeof(uintptr_t)) {
            const uintptr_t to_check = *reinterpret_cast<uintptr_t *>(stack_base + i);
            if (checkValid(to_check)) {
                // std::fprintf(stderr, "intercept::loader: Found gamestate ptr at %p as %p\n", stack_base + i, to_check);
                return to_check;
            }
        }

        // std::cerr << "intercept::loader: failed to find gamestate pointer" << std::endl;
        return 0x0;
    }
}
