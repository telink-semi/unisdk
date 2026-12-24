# SPDX-License-Identifier: Apache-2.0
#
# The orchestrator project, build/ (Makefile: -S <SDK>/cmake/orchestrator -DAPP=<app>), made by
# cmake/modules/orchestrator.cmake.

cmake_minimum_required(VERSION 3.20.0)
project(Telink_Orchestrator LANGUAGES NONE)

find_package(Telink REQUIRED)
