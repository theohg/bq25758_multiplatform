/**
 * @file bq25758_platform_i2c.h
 * @brief Platform-agnostic I2C helpers for BQ25758.
 *
 * The chip increments the register address by itself, so one read or write can
 * cover several registers. 16-bit registers are little-endian on the bus.
 *
 * @note Device addresses are always passed as 7-bit addresses.
 *       STM32 HAL shifts them internally; Arduino Wire and Pico SDK expect 7-bit.
 *
 * @copyright Copyright (c) 2026 Theo Heng
 * @license MIT License. See LICENSE file for details.
 */

#ifndef BQ25758_PLATFORM_I2C_H
#define BQ25758_PLATFORM_I2C_H

#include <stddef.h>
#include <stdint.h>

#include "bq25758_platform_config.h"

#ifdef BQ25758_PLATFORM_ARDUINO
    #include <Wire.h>
#endif

#if defined(PLATFORM_ARDUINO)
    typedef TwoWire* bus_handle_t;
#elif defined(PLATFORM_STM32)
    typedef I2C_HandleTypeDef* bus_handle_t;
#elif defined(PLATFORM_RP2040)
    typedef i2c_inst_t* bus_handle_t;
#else
    typedef void* bus_handle_t;
#endif

/** Longest transfer the driver makes: the four limit registers, 0x02 to 0x09. */
#define BQ25758_I2C_MAX_TRANSFER 8

/** @brief Read consecutive bytes, starting at register @p reg. */
bool bq25758_i2c_read_registers(bus_handle_t bus, uint8_t device_address, uint8_t reg, uint8_t* buffer, size_t length);

/** @brief Write consecutive bytes, starting at register @p reg. */
bool bq25758_i2c_write_registers(bus_handle_t bus, uint8_t device_address, uint8_t reg, const uint8_t* buffer, size_t length);

#endif /* BQ25758_PLATFORM_I2C_H */
