/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <asio/fiber.hpp>

#include <print>

static void do_sigsegv()
{
    std::print("{}: start\n", core::this_fiber::name());

    char* p = nullptr;
    *p = 1;
}

int main()
{
    core::fiber::catch_signals(SIGABRT, SIGSEGV, SIGBUS);

    core::fiber::spawn("timer", &do_sigsegv);
    core::fiber::schedule();

    return 0;
}
