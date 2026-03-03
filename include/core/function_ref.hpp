/* SPDX-License-Identifier: LGPL-2.1-or-later */

#pragma once

#include <core/function_traits.hpp>

#include <type_traits>
#include <utility>

namespace core
{

struct function_ref_base
{};

template <typename Function>
struct function_ref;

template <typename Function, typename Signature>
struct is_invocable : std::false_type
{};

template <typename Function, typename R, typename... Args>
struct is_invocable<Function, R(Args...)> : std::is_invocable_r<R, Function, Args...>
{};

template <typename Function, typename Signature>
concept invocable = is_invocable<Function, Signature>::value;

template <typename Return, typename... Args>
struct function_ref<Return(Args...)> : public function_ref_base
{
    using return_type = Return;
    using signature = Return(Args...);

    constexpr function_ref()
    {}
    constexpr function_ref(const function_ref&) = default;
    constexpr function_ref(function_ref&& old) : _ref(old._ref)
    {
        old._ref = {};
    }

    template <invocable<Return(Args...)> Function>
        requires(!std::derived_from<Function, function_ref_base>)
    constexpr function_ref(const Function& func) : _ref(store(func))
    {}

    template <invocable<Return(Args...)> Function>
        requires(!std::derived_from<Function, function_ref_base>)
    constexpr function_ref(Function& func) : _ref(store(func))
    {}
    constexpr operator bool() const
    {
        return _ref.valid();
    }
    constexpr function_ref& operator=(const function_ref&) = default;
    constexpr function_ref& operator=(function_ref&& old)
    {
        _ref = old._ref;
        old._ref = {};
        return *this;
    }
    constexpr function_ref& operator=(std::nullptr_t)
    {
        _ref = {};
        return *this;
    }
    template <is_callable Function>
        requires(!std::derived_from<Function, function_ref_base>)
    constexpr function_ref& operator=(const Function* func)
    {
        _ref = store(std::forward<const Function>(*func));
        return *this;
    }
    template <is_callable Function>
        requires(!std::derived_from<Function, function_ref_base>)
    constexpr function_ref& operator=(Function* func)
    {
        _ref = store(std::forward<Function>(*func));
        return *this;
    }
    template <typename... Args2>
    Return operator()(Args2&&... args) const
    {
        return _ref.invoke(std::forward<Args2>(args)...);
    }

    void* ptr() const noexcept
    {
        return _ref.ptr.callable;
    }

  private:
    union storage
    {
        const void* const_callable = nullptr;
        void* callable;
        void (*fn_ptr)();
    };

    struct reference
    {
        storage ptr;
        Return (*invoker)(const storage&, Args...) = nullptr;

        constexpr bool valid() const
        {
            return ptr.callable != nullptr;
        }

        template <typename... Args2>
        Return invoke(Args2&&... args) const
        {
            return invoker(ptr, std::forward<Args2>(args)...);
        }
    };

  private:
    static constexpr reference store(Return (*fn)(Args...))
    {
        return {reinterpret_cast<void*>(fn), [](const storage& ref, Args... args) -> Return {
                    auto fn = reinterpret_cast<Return (*)(Args...)>(ref.fn_ptr);
                    return fn(std::forward<Args>...);
                }};
    }

    template <typename Callable>
    static constexpr reference store(Callable&& callable)
    {
        using const_type = std::remove_reference_t<Callable>;
        using type = std::decay_t<Callable>;

        if constexpr (std::is_same_v<const_type, type>)
        {
            return {{.callable = std::addressof(callable)},
                    [](const storage& ref, Args... args) -> Return {
                        auto* object = reinterpret_cast<type*>(ref.callable);
                        return object->operator()(std::forward<Args>(args)...);
                    }};
        }
        else
        {
            return {{.const_callable = std::addressof(callable)},
                    [](const storage& ref, Args... args) -> Return {
                        const_type* object = reinterpret_cast<const_type*>(ref.const_callable);
                        return object->operator()(std::forward<Args>(args)...);
                    }};
        }
    }

  private:
    reference _ref;
};

template <typename F>
function_ref(F&) -> function_ref<function_traits_t<F>>;

template <typename F>
function_ref(const F&) -> function_ref<function_traits_t<const F>>;

} // namespace core
