# SPDX-License-Identifier: LGPL-2.1-or-later

project(
    'async',
    'cpp',
    default_options: [
        'werror=false',
        'warning_level=3',
        'cpp_std=c++23',
        'buildtype=minsize',
        #'buildtype=debug',
        #'buildtype=debugoptimized',
        #'buildtype=release',
        #'buildtype=plain',
        'b_ndebug=if-release',
        'b_lto=true',
    ],
)

boost_dep = dependency('boost', modules: ['context'], include_type: 'system', required: true)
unwind_dep = dependency('libunwind', required: true)

incdir = include_directories('include')

subdir('src')
subdir('examples')