/* SPDX-License-Identifier: LGPL-2.1-or-later */

#pragma once

#include <boost/asio/async_result.hpp>
#include <core/fiber.hpp>

namespace boost::asio::detail
{

namespace wq = ::core::wq;

template <typename... Signatures>
struct wait_return_type;

template <typename... Signatures>
struct wait_return_type<void(Signatures...)>
{
    using return_type = std::tuple<Signatures...>;
};

template <typename Signature>
struct wait_return_type<void(Signature)>
{
    using return_type = Signature;
};

template <typename... Signatures>
using wait_return_type_t = typename wait_return_type<Signatures...>::return_type;

struct fiber_handler_base
{
    constexpr fiber_handler_base(wq::head& wq) : _wq(wq)
    {}

    bool suspend()
    {
        return ::core::this_fiber::block_on(_wq);
    }

    void resume()
    {
        _wq.wake();
    }

  private:
    wq::head& _wq;
};

template <typename... CompletionArgs>
struct fiber_handler : fiber_handler_base
{
    using return_type = wait_return_type_t<CompletionArgs...>;

    constexpr fiber_handler(return_type& r, wq::head& wq) : fiber_handler_base(wq), _r(r)
    {}

    template <typename... Args>
        requires(sizeof...(Args) > 1)
    void operator()(Args&&... args)
    {
        _r = std::forward_as_tuple<Args...>(args...);
        resume();
    }

    template <typename Arg>
    void operator()(Arg&& arg)
    {
        _r = std::forward<Arg>(arg);
        resume();
    }

    return_type& _r;
};

} // namespace boost::asio::detail

namespace boost::asio
{

template <typename... Signatures>
struct async_result<::core::this_fiber::yield_context_t, Signatures...>
{
    using handler_type = detail::fiber_handler<Signatures...>;
    using return_type = typename handler_type::return_type;

    template <typename Initiation, typename... InitArgs>
    static auto initiate(Initiation&& init, const ::core::this_fiber::yield_context_t&,
                         InitArgs&&... args) -> return_type
    {
        return_type r;
        ::core::wq::head wq;
        handler_type h{r, wq};
        std::forward<Initiation>(init)(h, std::forward<InitArgs>(args)...);
        h.suspend();
        return r;
    }
};

} // namespace boost::asio
