#
# Copyright (c) 2025 Nordic Semiconductor ASA
#
# SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
#

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(sqspi_sample)

target_sources(app PRIVATE src/main.c)

set(SP_DIR ${ZEPHYR_NRFXLIB_MODULE_DIR}/softperipheral)
set(SQSPI_DIR ${SP_DIR}/sQSPI)

zephyr_library_compile_definitions(
  NRF_SQSPI_ENABLED=1
  NRF_SQSPI_MAX_NUM_DATA_LINES=4
  NRF_SQSPI_SP_FIRMWARE_ADDR=0x2003c000
)

zephyr_library_include_directories(
  ${SP_DIR}/include
  ${SQSPI_DIR}/include
  ${SQSPI_DIR}/include/${CONFIG_SOC}
)
zephyr_library_sources(
  ${SQSPI_DIR}/src/nrf_sqspi.c
)
