# BQ25758 Multiplatform Library

[![License](https://img.shields.io/github/license/theohg/bq25758_multiplatform)](LICENSE.txt)
[![Release](https://img.shields.io/github/v/release/theohg/bq25758_multiplatform)](https://github.com/theohg/bq25758_multiplatform/releases)
[![CI](https://img.shields.io/github/actions/workflow/status/theohg/bq25758_multiplatform/ci.yml?label=CI)](https://github.com/theohg/bq25758_multiplatform/actions)
![Platform](https://img.shields.io/badge/platform-Arduino%20%7C%20ESP32%20%7C%20STM32%20%7C%20RP2040-orange)
![PlatformIO](https://img.shields.io/badge/PlatformIO-compatible-brightgreen)
![Language](https://img.shields.io/badge/C%2B%2B-11-blue)

A C++ library for the **[BQ25758](https://www.ti.com/product/BQ25758)** and **[BQ25758A](https://www.ti.com/product/BQ25758A)** bidirectional buck-boost controllers from Texas Instruments via I2C. It supports Arduino, ESP32, STM32, and RP2040 targets and uses a per-instance bus handle so multiple buses or devices can be used without global transport state.

> **Status:** compiled for every supported platform and tested against a register model. Not yet tested on a real chip: 1.0.0 follows once it has been.

## Features

- **Two parts, one driver**: Reads the part number and applies the input range of the BQ25758 or BQ25758A
- **Multi-platform**: Single codebase for Arduino/ESP32 (Wire), STM32 (HAL), and RP2040
- **Bus-first design**: The active I2C bus is passed directly into the constructor
- **Limits**: Output voltage, output current, input current and input voltage, written in one transfer
- **Refuses bad values**: A setting outside the chip's or your board's range is not written
- **Detects lost settings**: `limitsIntact()` tells when a supply dip or the watchdog reset the chip
- **Monitoring**: Input and output voltage and current, thermistor, status, and faults
- **Everything else**: Reverse mode, bypass, overload pulses, PFM, gate drive, dead time, and interrupts

## Architecture

```mermaid
graph TD
        A[User Application] --> B[BQ25758 Driver Class]
        B --> C[I2C Abstraction Layer]
        C --> D{Platform?}
        D -->|Arduino / ESP32 / RP2040 Arduino core| E[Wire Library]
        D -->|STM32| F[HAL I2C]
        D -->|RP2040 Pico SDK| J[Pico SDK I2C]

        B --> G[Limits]
        B --> H[Converter Control]
        B --> I[Monitoring]

        G --> G1[setLimits]
        G --> G2[limitsIntact]
        H --> H1[enableConverter / disableConverter]
        H --> H2[resetWatchdog]
        I --> I1[readMeasurements]
        I --> I2[readStatus / readFlags]

        style A fill:#e1f5fe
        style B fill:#fff3e0
        style C fill:#f3e5f5
        style E fill:#e8f5e9
        style F fill:#e8f5e9
        style J fill:#e8f5e9
```

## Repository Layout

```text
include/
    bq25758.h
    bq25758_platform_config.h
    bq25758_platform_i2c.h
src/
    bq25758.cpp
    bq25758_platform_i2c.cpp
examples/
    basic_output/
    status_monitoring/
.github/workflows/
    ci.yml
    release.yml
```

## Installation

### PlatformIO

Add to your `platformio.ini`:

```ini
lib_deps =
    https://github.com/theohg/bq25758_multiplatform.git#v0.9.0
```

### Arduino IDE

Download the repository or a release zip, then add it through Sketch -> Include Library -> Add .ZIP Library.

### STM32 HAL / Pico SDK

Copy `include/` and `src/` into your project, make sure the correct HAL or Pico SDK headers are available to the compiler, and keep I2C initialization in your application code.

## Usage Pattern

1. Keep the `/CE` pin of the chip high. It powers up with the converter **enabled at 5 V**.
2. Initialize the I2C peripheral yourself.
3. Pass the active bus handle as constructor argument 1: `&Wire`, `&hi2c1`, `i2c0`, or `i2c1`.
4. Pass the 7-bit device address (`0x6B`), what your board can take, and the input sense resistor in mΩ.
5. Call `init()`, then `setLimits(...)`, then `enableConverter()`, and only then pull `/CE` low.
6. Call `resetWatchdog()` more often than the watchdog time, or the converter turns off.

For Arduino-based Pico builds, use `&Wire`. For pure Pico SDK builds, use `i2c0` or `i2c1` directly.

## Quick Start

### Arduino / ESP32 / RP2040 Arduino core

```cpp
#include <Wire.h>
#include <bq25758.h>

#define CE_PIN 6

// Board limits: 20 V and 5 A out, 5 A in, 5 mOhm input sense resistor
BQ25758 converter(&Wire, 0x6B, 20000, 5000, 5000, 5);

void setup() {
        pinMode(CE_PIN, OUTPUT);
        digitalWrite(CE_PIN, HIGH);
        Serial.begin(115200);
        Wire.begin();

        bq25758_limits_t limits;
        limits.outputVoltage = 12000;  // mV
        limits.outputCurrent = 2000;   // mA
        limits.inputCurrent  = 3000;   // mA
        limits.inputVoltage  = 4400;   // mV

        if (converter.init() && converter.setLimits(limits) && converter.enableConverter()) {
                digitalWrite(CE_PIN, LOW);
        }
}

void loop() {
        converter.resetWatchdog();
        if (!converter.limitsIntact()) {
                digitalWrite(CE_PIN, HIGH);
        }

        bq25758_measurements_t values;
        if (converter.readMeasurements(values)) {
                Serial.println(values.outputVoltage);
        }
        delay(1000);
}
```

### STM32 HAL / Pico SDK

```cpp
#include "bq25758.h"

BQ25758 converter(&hi2c1, 0x6B, 20000, 5000, 5000, 5);
// For a pure Pico SDK project, pass i2c0 or i2c1 instead of &hi2c1.

void app_init() {
        bq25758_limits_t limits;
        limits.outputVoltage = 12000;
        limits.outputCurrent = 2000;
        limits.inputCurrent  = 3000;
        limits.inputVoltage  = 4400;

        if (converter.init() && converter.setLimits(limits) && converter.enableConverter()) {
                // pull /CE low
        }
}
```

## Functional Overview

### Controller Capabilities

| Capability | Range |
|------------|-------|
| Input voltage | BQ25758: 4.2 to 60 V, BQ25758A: 4.4 to 60 V |
| Output voltage | 3.3 to 60 V in 20 mV steps |
| Output current limit | 0.4 to 20 A in 50 mA steps, with the 5 mΩ sense resistor the chip needs |
| Input current limit | 0.4 to 20 A in 50 mA steps with 5 mΩ, 1 to 50 A in 125 mA steps with 2 mΩ |
| Watchdog | Off, 40, 80 or 160 s |
| ADC | 13 to 15 bit, 6 to 24 ms per channel, continuous or one-shot |

## API Overview

### Setup

| Method | Description |
|--------|-------------|
| `init(watchdog)` | Check the part, converter off, ADC on, old flags cleared |
| `isConnected()` | Check that a BQ25758 or BQ25758A answers |
| `getPart()` / `getRevision()` | Which part and revision it is |
| `reset()` | Registers back to power-up values: 5 V and converter **enabled** |

### Limits

| Method | Description |
|--------|-------------|
| `setLimits(limits)` | Write all four limits in one transfer |
| `getLimits(limits)` | Read them back from the chip |
| `limitsIntact()` | True when the chip still holds what was written last |
| `setOutputVoltage(mV)` | Regulated output voltage |
| `setOutputCurrentLimit(mA)` | Most the output may deliver |
| `setInputCurrentLimit(mA)` | Most to take from the input |
| `setInputVoltageLimit(mV)` | Take less current when the input falls to this voltage |

### Converter and Watchdog

| Method | Description |
|--------|-------------|
| `enableConverter()` | Start. Refused until all limits are set and the chip still holds them |
| `disableConverter()` / `isConverterEnabled()` | Clear or read the enable bit |
| `setHighImpedance(enable)` | Stop the converter and its gate supply |
| `setBypassMode(enable)` | Connect input and output directly |
| `setPFM(enable)` / `setFastTransient(enable)` | Light-load efficiency, load-step response |
| `setOverloadMode(...)` | Short pulses above the current limits |
| `setWatchdog(time)` / `resetWatchdog()` | Choose and feed the watchdog |
| `setWatchdogStopsConverter(enable)` | What happens when it expires |

### Measurements and Status

| Method | Description |
|--------|-------------|
| `readMeasurements(values)` | Voltages [mV], currents [mA] and thermistor [% of REGN] together |
| `getInputVoltage()`, `getOutputCurrent()`, ... | One value, 0 when the read failed |
| `readStatus(status)` | Converter state, active limits, power good, faults |
| `readFlags(flags)` | Events and faults since the last call |
| `getFaults()` | Faults that are active now |
| `setInterrupts(events, faults)` | What pulses the INT pin |
| `configureADC(...)` / `setADCChannels(...)` | ADC mode, resolution and channels |
| `getLastError()` | Result of the last call |

### Pins, Discharge, and Reverse Mode

| Method | Description |
|--------|-------------|
| `setCEPin(enable)` | Whether the chip follows its /CE pin |
| `setCurrentLimitPins(output, input)` | Hardware limits on the IOUT and IIN pins |
| `setStatusPins(powerGood, stat)` | PG and STAT pins |
| `setGateStrength(...)` / `setDeadTime(...)` | Gate drive of the four MOSFETs |
| `setInputLoad(enable)` / `setOutputLoad(enable)` | Discharge with about 16 mA |
| `setReverseMode(enable)` | Convert from the output to the input |
| `setReverseVoltage(mV)`, `setReverseCurrentLimit(mA)`, `setReverseOutputCurrentLimit(limit)` | Limits in reverse mode |

## Examples

- `examples/basic_output/basic_output.ino`
- `examples/status_monitoring/status_monitoring.ino`

## Notes

- Device addresses are always 7-bit.
- The input sense resistor sets the scale of the input current limit and reading. Pass the value fitted on your board: the BQ25758 datasheet uses 2 mΩ, the BQ25758A datasheet 5 mΩ.
- Setters return `false` and write nothing when a value is out of range. Values are rounded down to the step of the chip.
- After a fault the chip restarts on its own once the fault is gone. Raise `/CE` or call `disableConverter()` to keep it off.
- The TS pin is only measured in forward mode. Its temperature limits work in reverse mode only.
- For Arduino-based Pico builds, use `&Wire`; for pure Pico SDK builds, pass `i2c0` or `i2c1`.
- PlatformIO CI compiles the examples on Arduino Nano, ESP32, STM32, and RP2040.

## You Like This Library? See Also

- [BQ25756E Multiplatform](https://github.com/theohg/bq25756e_multiplatform)
- [DRV8214 Multiplatform](https://github.com/theohg/drv8214_multiplatform)
- [INA228 Multiplatform](https://github.com/theohg/ina228_multiplatform)
- [INA237 Multiplatform](https://github.com/theohg/ina237_multiplatform)
- [TPS26750 Multiplatform](https://github.com/theohg/tps26750_multiplatform)

## License

MIT License. See [LICENSE.txt](LICENSE.txt) for details.

Copyright (c) 2026 Theo Heng
