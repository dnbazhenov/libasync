/* SPDX-License-Identifier: LGPL-2.1-or-later */

#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace core::pointer
{

struct math
{
    uintptr_t value;

    template <typename T>
        requires std::is_integral_v<T>
    constexpr math(T v) noexcept : value(static_cast<uintptr_t>(v))
    {}

    template <typename T>
        requires std::is_pointer_v<T>
    math(T v) noexcept : value(reinterpret_cast<uintptr_t>(v))
    {}

    template <typename T>
        requires std::is_integral_v<T>
    constexpr operator T() const noexcept
    {
        return static_cast<T>(value);
    }

    template <typename T>
        requires std::is_pointer_v<T>
    operator T() const noexcept
    {
        return reinterpret_cast<T>(value);
    }

    constexpr math dec(auto v) const noexcept
    {
        return value - math(v).value;
    }

    math operator-(auto v) const noexcept
    {
        return value - math(v).value;
    }

    math inc(auto v) const noexcept
    {
        return value + math(v).value;
    }

    math operator+(auto v) const noexcept
    {
        return value + math(v).value;
    }

    math align(auto v) const noexcept
    {
        return value & ~(math(v).value - 1);
    }
};

} // namespace core::pointer