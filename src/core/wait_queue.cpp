/* SPDX-License-Identifier: LGPL-2.1-or-later */

#include <core/wait_queue.hpp>

namespace core::wq
{

bool head::do_wake(bool cancel, bool wake_one)
{
    if (_waiters.empty())
    {
        return false;
    }

    do
    {
        auto& w = _waiters.front();

        _waiters.pop_front();

        w.wake_up(cancel);
    } while (!_waiters.empty() && !wake_one);

    return true;
}

} // namespace core::wq