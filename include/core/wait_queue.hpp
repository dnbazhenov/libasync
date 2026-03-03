/* SPDX-License-Identifier: LGPL-2.1-or-later */

#pragma once

#include <core/intrusive_list.hpp>

namespace core::wq
{

struct head;

struct node : intrusive::list_node
{
    node() = default;
    node(node&&) = default;
    node(head&);

    virtual void wake_up(bool canceled) = 0;
};

struct head
{
    head() = default;
    head(head&&);

    ~head()
    {
        cancel();
    }

    void add_waiter(node& n)
    {
        _waiters.push_back(n);
    }

    bool wake(bool wake_one = false)
    {
        return do_wake(false, wake_one);
    }

    void cancel()
    {
        do_wake(true, false);
    }

    bool empty() const
    {
        return _waiters.empty();
    }

    bool async_wait();

  private:
    bool do_wake(bool, bool);

  private:
    intrusive::list_head<node> _waiters;
};

} // namespace core::wq
