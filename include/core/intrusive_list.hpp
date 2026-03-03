/* SPDX-License-Identifier: LGPL-2.1-or-later */

#pragma once

#include <boost/intrusive/list.hpp>

namespace core::intrusive
{

using link_mode_type = boost::intrusive::link_mode_type;

template <link_mode_type Mode>
using link_mode = boost::intrusive::link_mode<Mode>;

using auto_unlink = link_mode<link_mode_type::auto_unlink>;

template <class... Options>
using node_base = boost::intrusive::list_base_hook<Options...>;

struct list_node : node_base<auto_unlink>
{
    list_node()
    {}

    list_node(list_node&& old)
    {
        old.swap_nodes(*this);
    }

    list_node& operator=(list_node&& old)
    {
        unlink();
        old.swap_nodes(*this);
        return *this;
    }
};

template <typename T>
using list_head = boost::intrusive::list<T, boost::intrusive::constant_time_size<false>>;

} // namespace core::intrusive
