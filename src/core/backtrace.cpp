/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#define UNW_LOCAL_ONLY
#include <cxxabi.h>
#include <libunwind.h>

#include <core/backtrace.hpp>

namespace core
{

struct proc_maps
{
    struct mapped_loc
    {
        std::string_view area;
        size_t offset;
    };

    struct map
    {
        std::string file;
        uintptr_t begin;
        uintptr_t end;
        size_t offset;
    };

    mapped_loc map_addr(const void*);

    static proc_maps get_proc_maps();

  private:
    proc_maps(std::vector<map>&& maps) : _maps(std::move(maps))
    {}

  private:
    std::vector<map> _maps;
};

proc_maps proc_maps::get_proc_maps()
{
    using fptr = std::unique_ptr<std::FILE, decltype([](auto f) { std::fclose(f); })>;

    auto f = fptr(std::fopen("/proc/self/maps", "r"));

    uintptr_t begin, end;
    unsigned long offset, unused;

    char perms[5];
    char file[1024];

    std::vector<map> maps;

    while (fgets(file, sizeof(file), f.get()))
    {
        auto r = std::sscanf(file, "%lx-%lx %4s %lx %lx:%lx %lx %s\n", &begin, &end, perms, &offset,
                             &unused, &unused, &unused, file);
        if (r < 8 || perms[2] != 'x')
        {
            continue;
        }

        maps.emplace_back(file, begin, end, offset);
    }

    return maps;
}

proc_maps::mapped_loc proc_maps::map_addr(const void* addr)
{
    uintptr_t v = reinterpret_cast<uintptr_t>(addr);

    for (const auto& m : _maps)
    {
        if (v < m.begin || v >= m.end)
        {
            continue;
        }

        v -= m.begin;
        v += m.offset;

        return {m.file, v};
    }

    return {};
}

void backtrace(size_t skip)
{
    unw_cursor_t cursor;
    unw_context_t context;

    auto maps = proc_maps::get_proc_maps();

    unw_getcontext(&context);
    unw_init_local(&cursor, &context);

    // skip frames
    while (skip-- && unw_step(&cursor))
        ;

    int n = 0;
    while (unw_step(&cursor))
    {
        unw_word_t ip, sp, off;

        unw_get_reg(&cursor, UNW_REG_IP, &ip);
        unw_get_reg(&cursor, UNW_REG_SP, &sp);

        static constexpr auto unknown = "<unknown>";
        char symbol[1024];
        const char* name = unknown;

        if (!unw_get_proc_name(&cursor, symbol, sizeof(symbol), &off))
        {
            size_t size = sizeof(symbol);
            abi::__cxa_demangle(symbol, symbol, &size, nullptr);
            name = symbol;
        }

        auto loc = maps.map_addr(reinterpret_cast<void*>(ip));

        if (loc.area.size())
        {
            backtrace_log(std::format(LOG_CRIT "#{:2} {:#08x} {} ({} + {:#x})\n", ++n, loc.offset,
                                      loc.area.data(), name, static_cast<uintptr_t>(off)));
        }
    }
}

void backtrace_log(std::string_view sv) __attribute__((weak));
void backtrace_log(std::string_view sv)
{
    std::fputs(sv.data(), stderr);
}

} // namespace core