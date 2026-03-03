/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <asio/fiber.hpp>

#include <print>

struct do_cancel
{
    static void operator()()
    {
        std::print("{}: start\n", core::this_fiber::name());

        // yield execution without blocking
        core::this_fiber::yield();

        std::print("{}: cancel\n", core::this_fiber::name());

        core::this_fiber::cancel();

        std::print("{}: finish\n", core::this_fiber::name());
    }
};

int main()
{
    core::fiber::spawn("main", do_cancel());
    core::fiber::schedule();

    return 0;
}
