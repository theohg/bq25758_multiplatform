# Changelog

All notable changes to this library are documented in this file. The format is
based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and this
project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [0.9.0] - 2026-12-31

### Added

- Initial release: multiplatform driver for the TI BQ25758 and BQ25758A bidirectional buck-boost controllers over I2C (Arduino, ESP32, STM32, RP2040), with CI and release workflows and example sketches.

### Known limitations

- Compiled for every supported platform and tested against a register model, but not yet on a real chip. 1.0.0 follows once it has been.
