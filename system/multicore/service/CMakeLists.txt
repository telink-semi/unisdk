# SPDX-License-Identifier: Apache-2.0
#
# What a CPU of a multi-core chip runs when it is on but has no application (APP_<CPU>=none): chosen by the
# orchestrator (cmake/modules/orchestrator.cmake). It has no prj.conf: its PM comes from its Kconfig.

cmake_minimum_required(VERSION 3.20.0)
find_package(Telink REQUIRED)
project(CPU_Service LANGUAGES C CXX)

target_sources(Telink PRIVATE main.c)
