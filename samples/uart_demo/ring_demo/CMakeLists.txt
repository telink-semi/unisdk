# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)
find_package(Telink REQUIRED)
project(UART_Ring_Demo LANGUAGES C CXX)

target_sources(Telink PRIVATE main.c)
