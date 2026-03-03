/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <boost/context/fiber.hpp>
#include <core/backtrace.hpp>
#include <core/fiber.hpp>
#include <core/intrusive_list.hpp>
#include <core/pointer_math.hpp>

#include <cstring>

namespace core
{

using boost_fiber = boost::context::fiber;

struct fiber_context : intrusive::list_node
{
    friend class fiber_impl;
    friend class fiber_scheduler;

    using invoker = function_ref<void()>;
    using deleter = void (*)(void*);

    fiber_context(const fiber_impl::ptr&, std::string&& name, exception_policy, boost_fiber&&,
                  invoker, deleter) noexcept;
    ~fiber_context();

    const std::string& name() const noexcept
    {
        return _name;
    }

    fiber_state state() const noexcept
    {
        return _state;
    }

    fiber::ptr task() const noexcept
    {
        return _task;
    }

    void block();
    void unblock();
    void cancel();

    void set_data(void*, deleter);
    void* get_data() const;

  private:
    void suspend();
    void resume();

    void run_task()
    {
        _invoker();
    }

    boost_fiber do_resume()
    {
        return std::move(_callee).resume();
    }

    boost_fiber do_suspend()
    {
        return std::move(_caller).resume();
    }

    void do_block();
    void do_unblock();

    void set_state(fiber_state);

  private:
    static boost_fiber fiber_task(boost_fiber&&);

    using data_ptr = std::unique_ptr<char, deleter>;

  private:
    // associated fiber pointer
    fiber_impl::ptr _task;
    // fiber name
    std::string _name;
    // exception policy
    exception_policy _policy;
    // pointer to the caller fiber
    boost_fiber _caller;
    // this coroutine fiber
    boost_fiber _callee;
    // function invoker
    invoker _invoker;
    // function object deleter
    deleter _deleter;
    // data
    data_ptr _data;
    // task state
    fiber_state _state = fiber_state::ready;
    // cancel pending
    bool _canceled = false;
    // blocked state
    bool _blocked = false;
};

struct fiber_scheduler
{
    ~fiber_scheduler();
    void schedule(function_ref<bool()> idle);
    void move_ready(fiber_context* ctx) noexcept;
    void move_sleep(fiber_context* ctx) noexcept;

    fiber_context* current()
    {
        return _current;
    }

  private:
    fiber_context* _current;
    intrusive::list_head<fiber_context> _ready;
    intrusive::list_head<fiber_context> _sleeping;
};

struct fiber_wake : wq::node
{
    fiber_wake(fiber_context* ctx) noexcept : _ctx(ctx)
    {}

    bool canceled() const noexcept
    {
        return _r;
    }

  protected:
    void wake_up(bool canceled) override
    {
        _r = canceled;
        _ctx->unblock();
    }

  private:
    fiber_context* _ctx;
    bool _r = false;
};

static fiber_scheduler scheduler;

fiber_context::fiber_context(const fiber_impl::ptr& task, std::string&& name,
                             exception_policy policy, boost_fiber&& callee, invoker invoker,
                             deleter deleter) noexcept :
    _task(task), _name(std::move(name)), _policy(policy), _callee(std::move(callee)),
    _invoker(invoker), _deleter(deleter), _data(nullptr, nullptr)
{
    _task->_context = this;
    scheduler.move_ready(this);
}

fiber_context::~fiber_context()
{
    _task->_context = nullptr;
    if (_deleter)
    {
        _deleter(_invoker.ptr());
    }
}

void fiber_context::suspend()
{
    if (_blocked)
    {
        do_block();
    }
    else
    {
        do_unblock();
    }

    _caller = do_suspend();
}

void fiber_context::block()
{
    if (!_blocked)
    {
        _blocked = true;
        if (scheduler.current() != this)
        {
            do_block();
        }
    }
}

void fiber_context::unblock()
{
    if (_blocked)
    {
        _blocked = false;
        if (scheduler.current() != this)
        {
            do_unblock();
        }
    }
}

void fiber_context::cancel()
{
    if (this == scheduler.current())
    {
        _canceled = true;
        throw boost::context::detail::forced_unwind();
    }
    else
    {
        auto canceled = std::move(_callee);
    }
}

void fiber_context::set_data(void* data, void (*cleanup)(void*))
{
    data_ptr n((char*)data, cleanup);
    _data.swap(n);
}

void* fiber_context::get_data() const
{
    return _data.get();
}

void fiber_context::resume()
{
    set_state(fiber_state::running);
    auto coro = do_resume();
    if (coro)
    {
        _callee = std::move(coro);
    }
}

void fiber_context::do_block()
{
    set_state(fiber_state::blocked);
    scheduler.move_sleep(this);
}

void fiber_context::do_unblock()
{
    set_state(fiber_state::ready);
    scheduler.move_ready(this);
}

void fiber_context::set_state(fiber_state s)
{
    // static constexpr const char* state_string[] = {"blocked", "ready", "running", "finished",
    //                                                "canceled"};
    // printf("%s: state = %s\n", _task->name().data(), state_string[static_cast<int>(s)]);
    _state = s;
}

boost_fiber fiber_context::fiber_task(boost_fiber&& caller)
{
    auto context = scheduler.current();

    try
    {
        context->_caller = std::move(caller);
        context->run_task();
    }
    catch (const boost::context::detail::forced_unwind&)
    {
        if (!context->_canceled)
        {
            // cancel called from the outide, rethrow
            throw;
        }
    }
    catch (const std::exception& e)
    {
        // TODO: log
        if (context->_policy == exception_policy::terminate_app)
        {
            std::terminate();
        }
    }

    auto coro = std::move(context->_callee);

    return std::move(context->_caller);
}

fiber_scheduler::~fiber_scheduler()
{
    while (!_ready.empty())
    {
        _ready.front().cancel();
    }

    while (!_sleeping.empty())
    {
        _sleeping.front().cancel();
    }
}
void fiber_scheduler::schedule(function_ref<bool()> idle = {})
{
    while (true)
    {
        if (_ready.empty())
        {
            if (!idle || !idle())
            {
                return;
            }

            continue;
        }

        _current = &_ready.front();

        _ready.pop_front();

        _current->resume();
        _current = nullptr;
    }
}

void fiber_scheduler::move_ready(fiber_context* ctx) noexcept
{
    if (ctx->is_linked())
    {
        ctx->unlink();
    }

    _ready.push_back(*ctx);
}

void fiber_scheduler::move_sleep(fiber_context* ctx) noexcept
{
    if (ctx->is_linked())
    {
        ctx->unlink();
    }

    _sleeping.push_back(*ctx);
}

struct fiber_allocator
{
    static void deallocate(boost::context::stack_context& sctx)
    {
        fiber_context* ctx =
            pointer::math(sctx.sp).dec(sizeof(fiber_context)).align(alignof(fiber_context));
        ctx->~fiber_context();
        boost::context::fixedsize_stack().deallocate(sctx);
    }
};

fiber_impl::fiber_stack::fiber_stack(fiber_stack&& s) :
    sctx(s.sctx), context(s.context), function(s.function)
{
    s.context = nullptr;
}

fiber_impl::fiber_stack::~fiber_stack()
{
    if (context)
    {
        fiber_allocator::deallocate(sctx);
    }
}

const std::string& fiber_impl::name() const
{
    if (!_context)
    {
        throw bad_fiber();
    }

    return _context->name();
}

fiber_state fiber_impl::state() const
{
    if (_context)
    {
        return _context->state();
    }

    return fiber_state::finished;
}

void fiber_impl::cancel() const
{
    if (!_context)
    {
        throw bad_fiber();
    }

    _context->cancel();
}

void fiber_impl::set_data(void* data, void (*cleanup)(void*)) const
{
    if (!_context)
    {
        throw bad_fiber();
    }

    _context->set_data(data, cleanup);
}

void* fiber_impl::get_data() const
{
    if (!_context)
    {
        throw bad_fiber();
    }

    return _context->get_data();
}

fiber_impl::ptr fiber_impl::current() noexcept
{
    if (auto ctx = scheduler.current())
    {
        return ctx->task();
    }

    return nullptr;
}

fiber_impl::ptr fiber_impl::current_or_throw()
{
    if (auto ctx = scheduler.current())
    {
        return ctx->task();
    }

    throw bad_fiber();
}

void fiber_impl::yield_current()
{
    if (auto ctx = scheduler.current())
    {
        ctx->suspend();
        return;
    }

    throw bad_fiber();
}

void fiber_impl::cancel_current()
{
    if (auto ctx = scheduler.current())
    {
        ctx->cancel();
    }

    throw bad_fiber();
}

bool fiber_impl::block_current(wq::head& wq)
{
    auto ctx = scheduler.current();

    if (!ctx)
    {
        throw bad_fiber();
    }

    fiber_wake waker(ctx);

    wq.add_waiter(waker);

    ctx->block();
    ctx->suspend();

    return waker.canceled();
}

void fiber_impl::schedule(core::function_ref<bool()> idle)
{
    if (scheduler.current())
    {
        throw forbidden_in_fiber();
    }

    scheduler.schedule(idle);
}

void fiber_impl::catch_signals(const sigset_t& set)
{

    static struct sigaction action[NSIG] = {};

    for (auto sig = 0; sig < NSIG; sig++)
    {
        if (!sigismember(&set, sig))
        {
            continue;
        }

        struct sigaction sa = {};

        sa.sa_flags = 0;
        sa.sa_handler = [](int sig) {
            auto f = scheduler.current();
            backtrace_log(std::format(LOG_CRIT "{}: caught signal {} ({})\n",
                                      f ? f->name() : "<main>", sig, strsignal(sig)));
            backtrace(1);
            sigaction(sig, &action[sig], nullptr);
            sigqueue(getpid(), sig, {});
        };

        sigaction(sig, &sa, &action[sig]);
    }
}

fiber_impl::fiber_stack fiber_impl::allocate_context(size_t stack_size, size_t func_size,
                                                     size_t func_align)
{
    fiber_stack stack;

    stack.sctx = boost::context::fixedsize_stack(stack_size).allocate();

    stack.context =
        pointer::math(stack.sctx.sp).dec(sizeof(fiber_context)).align(alignof(fiber_context));
    stack.function = pointer::math(stack.context).dec(func_size).align(func_align);

    return stack;
}

fiber_impl::ptr fiber_impl::init_context(fiber_stack& stack, std::string&& name,
                                         exception_policy policy, fiber_invoker invoker,
                                         fiber_deleter deleter)
{
    ptr task = new fiber_impl();

    boost::context::preallocated palloc{
        stack.function, pointer::math(stack.sctx.size).dec(stack.sctx.sp).inc(stack.function),
        stack.sctx};
    std::construct_at(stack.context, task, std::move(name), policy,
                      boost::context::fiber(std::allocator_arg, palloc, fiber_allocator(),
                                            &fiber_context::fiber_task),
                      invoker, deleter);

    // avoid deallocation
    stack.context = nullptr;

    return task;
}

const fiber::ptr& fiber::impl() const
{
    if (!_impl)
    {
        throw bad_fiber();
    }

    return _impl;
}

} // namespace core
