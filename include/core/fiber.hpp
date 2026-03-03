/* SPDX-License-Identifier: LGPL-2.1-or-later */

#pragma once

#include <boost/context/stack_context.hpp>
#include <boost/smart_ptr/intrusive_ptr.hpp>
#include <boost/smart_ptr/intrusive_ref_counter.hpp>
#include <core/function_ref.hpp>
#include <core/wait_queue.hpp>

#include <csignal>
#include <memory>
#include <stdexcept>
#include <type_traits>

namespace core
{

struct bad_fiber : std::logic_error
{
    bad_fiber() : std::logic_error("bad fiber")
    {}
};

struct forbidden_in_fiber : std::logic_error
{
    forbidden_in_fiber() : std::logic_error("forbidden inside fiber")
    {}
};

// fiber context is opaque, located on stack
class fiber_context;

enum class fiber_state
{
    blocked,  // not running, not ready to spawn
    ready,    // not running, ready to spawn
    running,  // running
    finished, // completed (un)successfully
};

enum exception_policy
{
    terminate_fiber,
    terminate_app,
};

class fiber_impl final :
    public boost::intrusive_ref_counter<fiber_impl, boost::thread_unsafe_counter>
{
    friend class fiber_context;
    struct fiber_stack
    {
        fiber_stack() = default;
        fiber_stack(fiber_stack&&);
        ~fiber_stack();

        boost::context::stack_context sctx;
        fiber_context* context = nullptr;
        void* function;
    };

    using fiber_invoker = function_ref<void()>;
    using fiber_deleter = void (*)(void*);

  public:
    using ptr = boost::intrusive_ptr<fiber_impl>;

    const std::string& name() const;

    fiber_state state() const;

    bool active() const noexcept
    {
        return state() != fiber_state::finished;
    }

    bool blocked() const noexcept
    {
        return state() == fiber_state::blocked;
    }

    bool finished() const noexcept
    {
        return state() == fiber_state::finished;
    }

    operator bool() const noexcept
    {
        return _context != nullptr;
    }

    bool operator!() const noexcept
    {
        return _context == nullptr;
    }

    void cancel() const;

    void set_data(void* data, void (*cleanup)(void*)) const;

    void set_data(auto& data) const
    {
        set_data(&data, nullptr);
    }

    void set_data(auto* data) const
    {
        using type = std::decay_t<decltype(data)>;
        set_data(data, [](void* d) { delete reinterpret_cast<type>(d); });
    }

    void* get_data() const;

  public:
    // get current fiber
    static ptr current() noexcept;

    // get current fiber, throw bad_fiber if not in fiber context
    static ptr current_or_throw();

    // yield current fiber
    static void yield_current();

    // cancel current fiber
    static void cancel_current();

    // block current fiber
    static bool block_current(wq::head&);

    // schedule fibers
    static void schedule(core::function_ref<bool()> idle = {});

    // spawn new fiber
    template <typename Name, typename Function>
    static ptr spawn(Name&& name, Function&& func, size_t stack_size, exception_policy policy)
    {
        using func_type = std::remove_reference_t<Function>;

        auto stack = allocate_context(stack_size, sizeof(func_type), alignof(func_type));

        auto movedFunc = new (stack.function) func_type(std::forward<Function>(func));

        return init_context(stack, std::forward<Name>(name), policy,
                            function_ref<void()>(*movedFunc),
                            reinterpret_cast<void (*)(void*)>(&std::destroy_at<func_type>));
    }

    // setup signal handlers which print backtrace
    static void catch_signals(auto... signum)
    {
        sigset_t set{};
        sigemptyset(&set);
        (sigaddset(&set, signum), ...);
        catch_signals(set);
    }

    static void catch_signals(const sigset_t& set);

  private:
    fiber_context* context() const;

  private:
    // allocate fiber stack along with context
    static fiber_stack allocate_context(size_t, size_t, size_t);

    // initialize fiber
    static ptr init_context(fiber_stack&, std::string&&, exception_policy, fiber_invoker,
                            fiber_deleter);

  private:
    fiber_context* _context;
};

struct fiber
{
    using ptr = fiber_impl::ptr;

    static constexpr auto default_stack_size = 128 * 1024;
    static constexpr auto default_exception_policy = exception_policy::terminate_app;

    fiber() noexcept = default;
    fiber(ptr&& impl) noexcept : _impl(std::move(impl))
    {}

    const std::string& name() const
    {
        return impl()->name();
    }

    auto state() const
    {
        return impl()->state();
    }

    bool active() const
    {
        return impl()->active();
    }

    bool blocked() const
    {
        return impl()->blocked();
    }

    bool finished() const
    {
        return impl()->finished();
    }

    void cancel() const
    {
        impl()->cancel();
    }

    operator bool() const noexcept
    {
        return _impl != nullptr;
    }

    bool operator!() const noexcept
    {
        return _impl == nullptr;
    }

    template <typename... Args>
    void set_data(Args&&... args) const
    {
        impl()->set_data(std::forward<Args>(args)...);
    }

    void* get_data() const
    {
        return impl()->get_data();
    }

  public:
    static fiber current() noexcept
    {
        return fiber_impl::current();
    }

    static void schedule(core::function_ref<bool()> idle = {})
    {
        fiber_impl::schedule(idle);
    }

    template <typename Name, typename Function>
    static fiber spawn(Name&& name, Function&& func, size_t stack_size = default_stack_size,
                       exception_policy policy = default_exception_policy)
    {
        return fiber_impl::spawn(std::forward<Name>(name), std::forward<Function>(func), stack_size,
                                 policy);
    }

    static void catch_signals(auto&&... signals)
    {
        fiber_impl::catch_signals(std::move(signals)...);
    }

  private:
    const ptr& impl() const;

  private:
    ptr _impl;
};

struct this_fiber
{
    // completion token for boost asio
    static constexpr struct yield_context_t
    {
    } yield_context{};

    // retrieve current fiber name
    static const std::string& name()
    {
        return fiber_impl::current_or_throw()->name();
    }

    static void* get_data()
    {
        return fiber_impl::current_or_throw()->get_data();
    }

    // yield current fiber
    static void yield()
    {
        fiber_impl::yield_current();
    }

    // cancel current fiber
    static void cancel()
    {
        fiber_impl::cancel_current();
    }

    // block on wait queue, returns true when block has been canceled
    static bool block_on(wq::head& wq)
    {
        return fiber_impl::block_current(wq);
    }
};

} // namespace core
