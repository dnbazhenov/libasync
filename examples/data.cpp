/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <asio/fiber.hpp>

#include <print>

struct data
{
    data(int v) : _v(v)
    {
        std::print("constructed\n");
    }
    ~data()
    {
        std::print("destructed\n");
    }

    void print()
    {
        std::print("data:{}\n", _v);
    }

    int _v;
};

struct do_task
{
    static void operator()()
    {
        std::print("{}: start\n", core::this_fiber::name());

        data* v = reinterpret_cast<data*>(core::this_fiber::get_data());

        v->print();
        std::print("{}: finish\n", core::this_fiber::name());
    }
};

int main()
{

    auto f = core::fiber::spawn("main", do_task());

    f.set_data(new data(5));

    core::fiber::schedule();

    return 0;
}
