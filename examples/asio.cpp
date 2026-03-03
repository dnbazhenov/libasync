/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <asio/fiber.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/system_timer.hpp>

#include <print>

static boost::asio::io_context io;

struct do_timer
{
    static void operator()()
    {
        std::print("{}: start\n", core::this_fiber::name());

        // yield execution without blocking
        core::this_fiber::yield();

        std::print("{}: waiting 5s\n", core::this_fiber::name());

        boost::asio::system_timer timer(io);

        timer.expires_after(std::chrono::seconds(5));

        // block on waitable timer
        timer.async_wait(core::this_fiber::yield_context);

        std::print("{}: finish\n", core::this_fiber::name());
    }
};

int main()
{
    core::fiber::spawn("timer", do_timer());

    core::fiber::schedule([&] {
        // run pending io handlers
        return io.poll() || io.run_one();
    });

    return 0;
}
