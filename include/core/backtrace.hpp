/* SPDX-License-Identifier: LGPL-2.1-or-later */

#pragma once

#include <cstddef>
#include <string_view>

namespace core
{

// print backtrace skipping first <skip> frames
void backtrace(size_t skip = 0);
void backtrace_log(std::string_view);

#define LOG_EMERG "<0>"   /* system is unusable */
#define LOG_ALERT "<1>"   /* action must be taken immediately */
#define LOG_CRIT "<2>"    /* critical conditions */
#define LOG_ERR "<3>"     /* error conditions */
#define LOG_WARNING "<4>" /* warning conditions */
#define LOG_NOTICE "<5>"  /* normal but significant condition */
#define LOG_INFO "<6>"    /* informational */
#define LOG_DEBUG "<7>"   /* debug-level messages */

} // namespace core