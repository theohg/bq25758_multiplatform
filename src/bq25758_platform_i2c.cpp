/**
 * @file bq25758_platform_i2c.cpp
 * @brief Platform-specific I2C helpers for the BQ25758 library.
 *
 * @copyright Copyright (c) 2026 Theo Heng
 * @license MIT License. See LICENSE file for details.
 */

#include "bq25758_platform_i2c.h"

#ifdef BQ25758_PLATFORM_RP2040
// Per-transaction I2C timeout for the RP2040 path. A blocking transfer can hang
// forever if a slave clock-stretches indefinitely or the bus locks up; bounding
// it lets the failure propagate through the existing bool returns instead of
// freezing the caller's loop. 5 ms is generous at 400 kHz (each byte ~22.5 us).
#define BQ25758_RP2040_I2C_TIMEOUT_US 5000u
#endif

#ifdef BQ25758_PLATFORM_STM32
// Per-transaction I2C timeout (ms) for the STM32 HAL path. HAL_MAX_DELAY blocks
// forever on the same clock-stretch/bus-lockup failures the RP2040 bound above
// guards against; 5 ms mirrors that bound so the failure propagates instead.
#define BQ25758_STM32_I2C_TIMEOUT_MS 5u
#endif

bool bq25758_i2c_read_registers(bus_handle_t bus, uint8_t device_address, uint8_t reg, uint8_t* buffer, size_t length)
{
  if (bus == NULL || buffer == NULL || length == 0 || length > BQ25758_I2C_MAX_TRANSFER)
  {
    return false;
  }

#ifdef BQ25758_PLATFORM_ARDUINO
  bus->beginTransmission(device_address);
  bus->write(reg);
  if (bus->endTransmission(false) != 0)
  {
    return false;
  }

  if (bus->requestFrom(device_address, static_cast<uint8_t>(length)) != length)
  {
    return false;
  }

  for (size_t index = 0; index < length; ++index)
  {
    if (!bus->available())
    {
      return false;
    }
    buffer[index] = bus->read();
  }
  return true;
#elif defined(BQ25758_PLATFORM_STM32)
  return HAL_I2C_Mem_Read(bus, (uint16_t)(device_address << 1), reg, I2C_MEMADD_SIZE_8BIT, buffer, (uint16_t)length, BQ25758_STM32_I2C_TIMEOUT_MS) == HAL_OK;
#elif defined(BQ25758_PLATFORM_RP2040)
  if (i2c_write_timeout_us(bus, device_address, &reg, 1, true, BQ25758_RP2040_I2C_TIMEOUT_US) != 1)
  {
    return false;
  }
  return i2c_read_timeout_us(bus, device_address, buffer, length, false, BQ25758_RP2040_I2C_TIMEOUT_US) == (int)length;
#else
  (void)device_address;
  (void)reg;
  return false;
#endif
}

bool bq25758_i2c_write_registers(bus_handle_t bus, uint8_t device_address, uint8_t reg, const uint8_t* buffer, size_t length)
{
  if (bus == NULL || buffer == NULL || length == 0 || length > BQ25758_I2C_MAX_TRANSFER)
  {
    return false;
  }

#ifdef BQ25758_PLATFORM_ARDUINO
  bus->beginTransmission(device_address);
  bus->write(reg);
  bus->write(buffer, length);
  return bus->endTransmission() == 0;
#elif defined(BQ25758_PLATFORM_STM32)
  return HAL_I2C_Mem_Write(bus, (uint16_t)(device_address << 1), reg, I2C_MEMADD_SIZE_8BIT, const_cast<uint8_t*>(buffer), (uint16_t)length, BQ25758_STM32_I2C_TIMEOUT_MS) == HAL_OK;
#elif defined(BQ25758_PLATFORM_RP2040)
  uint8_t payload[1 + BQ25758_I2C_MAX_TRANSFER];
  payload[0] = reg;
  memcpy(payload + 1, buffer, length);
  return i2c_write_timeout_us(bus, device_address, payload, length + 1, false, BQ25758_RP2040_I2C_TIMEOUT_US) == (int)(length + 1);
#else
  (void)device_address;
  (void)reg;
  return false;
#endif
}
