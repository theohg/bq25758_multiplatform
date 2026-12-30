/**
 * @file bq25758.cpp
 * @brief Implementation of the BQ25758 driver class.
 *
 * @copyright Copyright (c) 2026 Theo Heng
 * @license MIT License. See LICENSE file for details.
 */

#include "bq25758.h"

//      REGISTERS                       ADDRESS    BITS  RW
#define BQ25758_OUTPUT_CURRENT         0x02    //  16   RW
#define BQ25758_OUTPUT_VOLTAGE         0x04    //  16   RW
#define BQ25758_INPUT_CURRENT          0x06    //  16   RW
#define BQ25758_INPUT_VOLTAGE          0x08    //  16   RW
#define BQ25758_REVERSE_CURRENT        0x0A    //  16   RW
#define BQ25758_REVERSE_VOLTAGE        0x0C    //  16   RW
#define BQ25758_TIMER                  0x15    //   8   RW
#define BQ25758_CONVERTER              0x17    //   8   RW
#define BQ25758_PINS                   0x18    //   8   RW
#define BQ25758_POWER_PATH             0x19    //   8   RW
#define BQ25758_BYPASS_OVERLOAD        0x1E    //   8   RW
#define BQ25758_STATUS_1               0x21    //   8   R-
#define BQ25758_FAULT_STATUS           0x24    //   8   R-
#define BQ25758_FLAG_1                 0x25    //   8   R-  cleared by reading
#define BQ25758_MASK_1                 0x28    //   8   RW
#define BQ25758_ADC_CONTROL            0x2B    //   8   RW
#define BQ25758_ADC_CHANNELS           0x2C    //   8   RW
#define BQ25758_INPUT_CURRENT_ADC      0x2D    //  16   R-
#define BQ25758_OUTPUT_CURRENT_ADC     0x2F    //  16   R-
#define BQ25758_INPUT_VOLTAGE_ADC      0x31    //  16   R-
#define BQ25758_OUTPUT_VOLTAGE_ADC     0x33    //  16   R-
#define BQ25758_THERMISTOR_ADC         0x37    //  16   R-
#define BQ25758_GATE_STRENGTH          0x3B    //   8   RW
#define BQ25758_DEAD_TIME              0x3C    //   8   RW
#define BQ25758_PART_INFO              0x3D    //   8   R-
#define BQ25758_REVERSE_MODE_CURRENT   0x62    //   8   RW


//  TIMER MASKS (register 0x15)
#define BQ25758_TIMER_WATCHDOG         0x30


//  CONVERTER MASKS (register 0x17)
#define BQ25758_CONV_WD_RST            0x20
#define BQ25758_CONV_DIS_CE_PIN        0x10
#define BQ25758_CONV_WD_KEEPS_ENABLE   0x08
#define BQ25758_CONV_EN_HIZ            0x04
#define BQ25758_CONV_OUTPUT_LOAD       0x02
#define BQ25758_CONV_ENABLE            0x01


//  PIN MASKS (register 0x18)
#define BQ25758_PINS_EN_IOUT           0x80
#define BQ25758_PINS_EN_IIN            0x40
#define BQ25758_PINS_DIS_PG            0x20
#define BQ25758_PINS_DIS_STAT          0x10


//  POWER PATH MASKS (register 0x19)
#define BQ25758_PATH_REG_RST           0x80
#define BQ25758_PATH_INPUT_LOAD        0x40
#define BQ25758_PATH_EN_PFM            0x20
#define BQ25758_PATH_EN_REVERSE        0x01


//  BYPASS AND OVERLOAD MASKS (register 0x1E)
#define BQ25758_OVLD_50_MS             0x40
#define BQ25758_OVLD_BYPASS            0x10
#define BQ25758_OVLD_TMAX              0x08
#define BQ25758_OVLD_3_LEVELS          0x04
#define BQ25758_OVLD_2X                0x02
#define BQ25758_OVLD_ENABLE            0x01


//  ADC MASKS (register 0x2B)
#define BQ25758_ADC_CTRL_ENABLE        0x80
#define BQ25758_ADC_CTRL_ONE_SHOT      0x40
#define BQ25758_ADC_CTRL_AVERAGE       0x08


//  PART INFORMATION (register 0x3D)
#define BQ25758_PART_NUMBER            0x78
#define BQ25758_PART_NUMBER_BQ25758    0x20
#define BQ25758_PART_NUMBER_BQ25758A   0x08
#define BQ25758_PART_REVISION          0x07


//  REVERSE MODE CURRENT (register 0x62)
#define BQ25758_REV_CURRENT            0xC0
#define BQ25758_REV_FAST_TRANSIENT     0x02


//  LIMITS. A limit is a number of steps, two bits up in its register.
//  The chip sees currents as a voltage across the sense resistor, 0.25 mV per step.
#define BQ25758_CURRENT_STEP_UV        250
#define BQ25758_CURRENT_STEPS_MIN      8
#define BQ25758_CURRENT_STEPS_MAX      400
#define BQ25758_VOLTAGE_STEP_MV        20
#define BQ25758_OUTPUT_SHUNT_MOHM      5

//  order of the limits in the chip, from register 0x02 on
enum { LIMIT_OUTPUT_CURRENT, LIMIT_OUTPUT_VOLTAGE, LIMIT_INPUT_CURRENT, LIMIT_INPUT_VOLTAGE };

static uint16_t wordFrom(const uint8_t* bytes)
{
  return (uint16_t)(bytes[0] | (uint16_t)bytes[1] << 8);
}


////////////////////////////////////////////////////////
//
//  CONSTRUCTOR
//
BQ25758::BQ25758(bus_handle_t bus, uint8_t address, uint16_t maxOutputVoltage, uint16_t maxOutputCurrent, uint16_t maxInputCurrent, uint8_t inputShunt)
{
  _bus              = bus;
  _address          = address;
  _maxOutputVoltage = maxOutputVoltage;
  _maxOutputCurrent = maxOutputCurrent;
  _maxInputCurrent  = maxInputCurrent;
  _inputShunt       = inputShunt < 2 ? 2 : inputShunt > 10 ? 10 : inputShunt;
  _part             = BQ25758_PART_UNKNOWN;
  _error            = BQ25758_OK;
  memset(_limits, 0, sizeof(_limits));
}


bool BQ25758::init(bq25758_watchdog_enum watchdog)
{
  memset(_limits, 0, sizeof(_limits));

  if (!isConnected()) return false;

  //  Converter off first. Every other bit of this register is off in the wanted state:
  //  /CE pin active, HIZ off, output load off, converter off when the watchdog expires.
  if (!_write8(BQ25758_CONVERTER, BQ25758_CONV_WD_RST)) return false;

  bq25758_flags_t flags;
  return setWatchdog(watchdog)
      && _write8(BQ25758_POWER_PATH, 0)
      && _modify(BQ25758_BYPASS_OVERLOAD, BQ25758_OVLD_BYPASS | BQ25758_OVLD_ENABLE, 0)
      && setCurrentLimitPins(true, true)
      && setADCChannels(BQ25758_ADC_ALL)
      && configureADC(BQ25758_ADC_CONTINUOUS)
      && readFlags(flags);
}


bool BQ25758::isConnected()
{
  uint8_t info;
  if (!_read(BQ25758_PART_INFO, &info, 1)) return false;

  switch (info & BQ25758_PART_NUMBER)
  {
    case BQ25758_PART_NUMBER_BQ25758:  _part = BQ25758_PART_BQ25758;  return true;
    case BQ25758_PART_NUMBER_BQ25758A: _part = BQ25758_PART_BQ25758A; return true;
    default:                           _part = BQ25758_PART_UNKNOWN;  return _fail(BQ25758_ERR_DEVICE);
  }
}


bq25758_part_enum BQ25758::getPart()
{
  return _part;
}


uint8_t BQ25758::getAddress()
{
  return _address;
}


uint8_t BQ25758::getRevision()
{
  uint8_t info;
  return _read(BQ25758_PART_INFO, &info, 1) ? info & BQ25758_PART_REVISION : 0;
}


bool BQ25758::reset()
{
  memset(_limits, 0, sizeof(_limits));
  return _write8(BQ25758_POWER_PATH, BQ25758_PATH_REG_RST);
}


////////////////////////////////////////////////////////
//
//  LIMITS
//
bool BQ25758::setLimits(const bq25758_limits_t& limits)
{
  uint16_t values[4];
  values[LIMIT_OUTPUT_CURRENT] = limits.outputCurrent;
  values[LIMIT_OUTPUT_VOLTAGE] = limits.outputVoltage;
  values[LIMIT_INPUT_CURRENT]  = limits.inputCurrent;
  values[LIMIT_INPUT_VOLTAGE]  = limits.inputVoltage;

  uint8_t bytes[8];
  for (uint8_t i = 0; i < 4; i++)
  {
    if (!_inRange(i, values[i])) return _fail(BQ25758_ERR_PARAM);
    values[i]        = _toRegister(i, values[i]);
    bytes[2 * i]     = values[i] & 0xFF;
    bytes[2 * i + 1] = values[i] >> 8;
  }
  //  A write that broke off leaves a mix behind: forget the old values, so that
  //  limitsIntact() is false until a write succeeds.
  memset(_limits, 0, sizeof(_limits));
  if (!_write(BQ25758_OUTPUT_CURRENT, bytes, 8)) return false;
  memcpy(_limits, values, sizeof(_limits));
  return true;
}


bool BQ25758::getLimits(bq25758_limits_t& limits)
{
  uint8_t bytes[8];
  if (!_read(BQ25758_OUTPUT_CURRENT, bytes, 8)) return false;

  uint16_t values[4];
  for (uint8_t i = 0; i < 4; i++)
  {
    values[i] = _fromRegister(i, wordFrom(bytes + 2 * i));
  }
  limits.outputCurrent = values[LIMIT_OUTPUT_CURRENT];
  limits.outputVoltage = values[LIMIT_OUTPUT_VOLTAGE];
  limits.inputCurrent  = values[LIMIT_INPUT_CURRENT];
  limits.inputVoltage  = values[LIMIT_INPUT_VOLTAGE];
  return true;
}


bool BQ25758::setOutputVoltage(uint16_t millivolts)
{
  return _writeLimit(LIMIT_OUTPUT_VOLTAGE, millivolts);
}


bool BQ25758::setOutputCurrentLimit(uint16_t milliamps)
{
  return _writeLimit(LIMIT_OUTPUT_CURRENT, milliamps);
}


bool BQ25758::setInputCurrentLimit(uint16_t milliamps)
{
  return _writeLimit(LIMIT_INPUT_CURRENT, milliamps);
}


bool BQ25758::setInputVoltageLimit(uint16_t millivolts)
{
  return _writeLimit(LIMIT_INPUT_VOLTAGE, millivolts);
}


bool BQ25758::limitsIntact()
{
  uint8_t bytes[8];
  if (!_read(BQ25758_OUTPUT_CURRENT, bytes, 8)) return false;
  for (uint8_t i = 0; i < 4; i++)
  {
    if (_limits[i] == 0 || wordFrom(bytes + 2 * i) != _limits[i]) return _fail(BQ25758_ERR_LIMITS);
  }
  return true;
}


////////////////////////////////////////////////////////
//
//  CONVERTER
//
bool BQ25758::enableConverter()
{
  if (!limitsIntact()) return false;
  return _modify(BQ25758_CONVERTER, BQ25758_CONV_ENABLE, BQ25758_CONV_ENABLE);
}


bool BQ25758::disableConverter()
{
  return _modify(BQ25758_CONVERTER, BQ25758_CONV_ENABLE, 0);
}


bool BQ25758::isConverterEnabled()
{
  uint8_t value;
  return _read(BQ25758_CONVERTER, &value, 1) && (value & BQ25758_CONV_ENABLE);
}


bool BQ25758::setHighImpedance(bool enable)
{
  return _modify(BQ25758_CONVERTER, BQ25758_CONV_EN_HIZ, enable ? BQ25758_CONV_EN_HIZ : 0);
}


bool BQ25758::setBypassMode(bool enable)
{
  return _modify(BQ25758_BYPASS_OVERLOAD, BQ25758_OVLD_BYPASS, enable ? BQ25758_OVLD_BYPASS : 0);
}


bool BQ25758::setPFM(bool enable)
{
  return _modify(BQ25758_POWER_PATH, BQ25758_PATH_EN_PFM, enable ? BQ25758_PATH_EN_PFM : 0);
}


bool BQ25758::setFastTransient(bool enable)
{
  return _modify(BQ25758_REVERSE_MODE_CURRENT, BQ25758_REV_FAST_TRANSIENT, enable ? BQ25758_REV_FAST_TRANSIENT : 0);
}


bool BQ25758::setOverloadMode(bool enable, bool doubleCurrent, bool longPulse, bool threeLevels, bool limitRate)
{
  uint8_t mask = BQ25758_OVLD_50_MS | BQ25758_OVLD_TMAX | BQ25758_OVLD_3_LEVELS | BQ25758_OVLD_2X | BQ25758_OVLD_ENABLE;
  uint8_t value = 0;
  if (enable)        value |= BQ25758_OVLD_ENABLE;
  if (doubleCurrent) value |= BQ25758_OVLD_2X;
  if (longPulse)     value |= BQ25758_OVLD_50_MS;
  if (threeLevels)   value |= BQ25758_OVLD_3_LEVELS;
  if (limitRate)     value |= BQ25758_OVLD_TMAX;
  return _modify(BQ25758_BYPASS_OVERLOAD, mask, value);
}


////////////////////////////////////////////////////////
//
//  WATCHDOG
//
bool BQ25758::setWatchdog(bq25758_watchdog_enum watchdog)
{
  return _modify(BQ25758_TIMER, BQ25758_TIMER_WATCHDOG, (uint8_t)(watchdog << 4));
}


bool BQ25758::resetWatchdog()
{
  return _modify(BQ25758_CONVERTER, BQ25758_CONV_WD_RST, BQ25758_CONV_WD_RST);
}


bool BQ25758::setWatchdogStopsConverter(bool enable)
{
  return _modify(BQ25758_CONVERTER, BQ25758_CONV_WD_KEEPS_ENABLE, enable ? 0 : BQ25758_CONV_WD_KEEPS_ENABLE);
}


////////////////////////////////////////////////////////
//
//  MEASUREMENTS
//
bool BQ25758::configureADC(bq25758_adc_mode_enum mode, bq25758_adc_resolution_enum resolution, bool average)
{
  uint8_t value = (uint8_t)(resolution << 4);
  if (mode != BQ25758_ADC_OFF)      value |= BQ25758_ADC_CTRL_ENABLE;
  if (mode == BQ25758_ADC_ONE_SHOT) value |= BQ25758_ADC_CTRL_ONE_SHOT;
  if (average)                       value |= BQ25758_ADC_CTRL_AVERAGE;
  return _write8(BQ25758_ADC_CONTROL, value);
}


bool BQ25758::setADCChannels(uint8_t channels)
{
  //  a set bit turns the channel off in the chip
  return _modify(BQ25758_ADC_CHANNELS, BQ25758_ADC_ALL, (uint8_t)~channels & BQ25758_ADC_ALL);
}


//  4 uV steps across the input sense resistor
int32_t BQ25758::_inputCurrentFrom(uint16_t raw)
{
  return (int32_t)(int16_t)raw * 4 / _inputShunt;
}


//  2 mA steps
static int32_t outputCurrentFrom(uint16_t raw)
{
  return (int32_t)(int16_t)raw * 2;
}


//  2 mV steps
static uint16_t voltageFrom(uint16_t raw)
{
  return (uint16_t)((raw & 0x7FFF) * 2);
}


//  1/1024 steps
static float percentFrom(uint16_t raw)
{
  return (raw & 0x03FF) * 0.09765625f;
}


bool BQ25758::readMeasurements(bq25758_measurements_t& values)
{
  uint8_t bytes[8], thermistor[2];
  if (!_read(BQ25758_INPUT_CURRENT_ADC, bytes, 8) || !_read(BQ25758_THERMISTOR_ADC, thermistor, 2)) return false;

  values.inputCurrent  = _inputCurrentFrom(wordFrom(bytes));
  values.outputCurrent = outputCurrentFrom(wordFrom(bytes + 2));
  values.inputVoltage  = voltageFrom(wordFrom(bytes + 4));
  values.outputVoltage = voltageFrom(wordFrom(bytes + 6));
  values.thermistor    = percentFrom(wordFrom(thermistor));
  return true;
}


uint16_t BQ25758::getInputVoltage()
{
  return voltageFrom(_read16(BQ25758_INPUT_VOLTAGE_ADC));
}


int32_t BQ25758::getInputCurrent()
{
  return _inputCurrentFrom(_read16(BQ25758_INPUT_CURRENT_ADC));
}


uint16_t BQ25758::getOutputVoltage()
{
  return voltageFrom(_read16(BQ25758_OUTPUT_VOLTAGE_ADC));
}


int32_t BQ25758::getOutputCurrent()
{
  return outputCurrentFrom(_read16(BQ25758_OUTPUT_CURRENT_ADC));
}


float BQ25758::getThermistorPercent()
{
  return percentFrom(_read16(BQ25758_THERMISTOR_ADC));
}


////////////////////////////////////////////////////////
//
//  STATUS
//
bool BQ25758::readStatus(bq25758_status_t& status)
{
  uint8_t bytes[4];
  if (!_read(BQ25758_STATUS_1, bytes, 4)) return false;

  switch (bytes[0] & 0x07)
  {
    case 0:  status.converter = BQ25758_NOT_SWITCHING;    break;
    case 3:  status.converter = BQ25758_CONSTANT_CURRENT; break;
    case 4:
    case 5:
    case 6:  status.converter = BQ25758_CONSTANT_VOLTAGE; break;
    default: status.converter = BQ25758_UNKNOWN_STATE;    break;
  }
  status.adcDone           = bytes[0] & 0x80;
  status.inputCurrentLimit = bytes[0] & 0x40;
  status.inputVoltageLimit = bytes[0] & 0x20;
  status.watchdogExpired   = bytes[0] & 0x08;
  status.powerGood         = bytes[1] & 0x80;
  status.thermistor        = (bq25758_thermistor_enum)(bytes[1] >> 4 & 0x07);
  status.reverse           = bytes[2] & 0x04;
  status.faults            = bytes[3] & BQ25758_FAULT_ALL;
  return true;
}


bool BQ25758::readFlags(bq25758_flags_t& flags)
{
  uint8_t bytes[3];
  if (!_read(BQ25758_FLAG_1, bytes, 3)) return false;
  flags.events = wordFrom(bytes) & BQ25758_EVENT_ALL;
  flags.faults = bytes[2] & BQ25758_FAULT_ALL;
  return true;
}


uint8_t BQ25758::getFaults()
{
  uint8_t value;
  if (!_read(BQ25758_FAULT_STATUS, &value, 1)) return BQ25758_FAULT_ALL;
  return value & BQ25758_FAULT_ALL;
}


bool BQ25758::setInterrupts(uint16_t events, uint8_t faults)
{
  //  a set bit masks the interrupt in the chip
  uint16_t eventMask = (uint16_t)~events & BQ25758_EVENT_ALL;
  uint8_t bytes[3];
  bytes[0] = eventMask & 0xFF;
  bytes[1] = eventMask >> 8;
  bytes[2] = (uint8_t)~faults & BQ25758_FAULT_ALL;
  return _write(BQ25758_MASK_1, bytes, 3);
}


////////////////////////////////////////////////////////
//
//  PINS AND GATE DRIVE
//
bool BQ25758::setCEPin(bool enable)
{
  return _modify(BQ25758_CONVERTER, BQ25758_CONV_DIS_CE_PIN, enable ? 0 : BQ25758_CONV_DIS_CE_PIN);
}


bool BQ25758::setCurrentLimitPins(bool output, bool input)
{
  uint8_t value = 0;
  if (output) value |= BQ25758_PINS_EN_IOUT;
  if (input)  value |= BQ25758_PINS_EN_IIN;
  return _modify(BQ25758_PINS, BQ25758_PINS_EN_IOUT | BQ25758_PINS_EN_IIN, value);
}


bool BQ25758::setStatusPins(bool powerGood, bool stat)
{
  uint8_t value = 0;
  if (!powerGood) value |= BQ25758_PINS_DIS_PG;
  if (!stat)      value |= BQ25758_PINS_DIS_STAT;
  return _modify(BQ25758_PINS, BQ25758_PINS_DIS_PG | BQ25758_PINS_DIS_STAT, value);
}


bool BQ25758::setGateStrength(bq25758_gate_enum buckHigh, bq25758_gate_enum buckLow, bq25758_gate_enum boostHigh, bq25758_gate_enum boostLow)
{
  return _write8(BQ25758_GATE_STRENGTH, (uint8_t)(boostHigh << 6 | buckHigh << 4 | boostLow << 2 | buckLow));
}


bool BQ25758::setDeadTime(bq25758_dead_time_enum buck, bq25758_dead_time_enum boost)
{
  return _write8(BQ25758_DEAD_TIME, (uint8_t)(boost << 2 | buck));
}


////////////////////////////////////////////////////////
//
//  DISCHARGE
//
bool BQ25758::setInputLoad(bool enable)
{
  return _modify(BQ25758_POWER_PATH, BQ25758_PATH_INPUT_LOAD, enable ? BQ25758_PATH_INPUT_LOAD : 0);
}


bool BQ25758::setOutputLoad(bool enable)
{
  return _modify(BQ25758_CONVERTER, BQ25758_CONV_OUTPUT_LOAD, enable ? BQ25758_CONV_OUTPUT_LOAD : 0);
}


////////////////////////////////////////////////////////
//
//  REVERSE MODE
//
bool BQ25758::setReverseMode(bool enable)
{
  return _modify(BQ25758_POWER_PATH, BQ25758_PATH_EN_REVERSE, enable ? BQ25758_PATH_EN_REVERSE : 0);
}


bool BQ25758::setReverseVoltage(uint16_t millivolts)
{
  if (millivolts < BQ25758_MIN_OUTPUT_MV || millivolts > BQ25758_MAX_VOLTAGE_MV) return _fail(BQ25758_ERR_PARAM);
  return _write16(BQ25758_REVERSE_VOLTAGE, _toRegister(LIMIT_OUTPUT_VOLTAGE, millivolts));
}


bool BQ25758::setReverseCurrentLimit(uint16_t milliamps)
{
  if (!_inRange(LIMIT_INPUT_CURRENT, milliamps)) return _fail(BQ25758_ERR_PARAM);
  return _write16(BQ25758_REVERSE_CURRENT, _toRegister(LIMIT_INPUT_CURRENT, milliamps));
}


bool BQ25758::setReverseOutputCurrentLimit(bq25758_reverse_current_enum limit)
{
  return _modify(BQ25758_REVERSE_MODE_CURRENT, BQ25758_REV_CURRENT, (uint8_t)(limit << 6));
}


int BQ25758::getLastError()
{
  return _error;
}


////////////////////////////////////////////////////////
//
//  PRIVATE
//
bool BQ25758::_fail(int error)
{
  _error = error;
  return false;
}


bool BQ25758::_read(uint8_t reg, uint8_t* buffer, uint8_t length)
{
  _error = BQ25758_OK;
  if (_bus == NULL) return _fail(BQ25758_ERR_HANDLE);
  if (!bq25758_i2c_read_registers(_bus, _address, reg, buffer, length)) return _fail(BQ25758_ERR_I2C);
  return true;
}


bool BQ25758::_write(uint8_t reg, const uint8_t* buffer, uint8_t length)
{
  _error = BQ25758_OK;
  if (_bus == NULL) return _fail(BQ25758_ERR_HANDLE);
  if (!bq25758_i2c_write_registers(_bus, _address, reg, buffer, length)) return _fail(BQ25758_ERR_I2C);
  return true;
}


bool BQ25758::_write8(uint8_t reg, uint8_t value)
{
  return _write(reg, &value, 1);
}


bool BQ25758::_write16(uint8_t reg, uint16_t value)
{
  uint8_t bytes[2] = { (uint8_t)(value & 0xFF), (uint8_t)(value >> 8) };
  return _write(reg, bytes, 2);
}


uint16_t BQ25758::_read16(uint8_t reg)
{
  uint8_t bytes[2];
  if (!_read(reg, bytes, 2)) return 0;
  return wordFrom(bytes);
}


//  change the bits of mask to those of value, keep the others
bool BQ25758::_modify(uint8_t reg, uint8_t mask, uint8_t value)
{
  uint8_t old;
  if (!_read(reg, &old, 1)) return false;
  uint8_t changed = (uint8_t)((old & ~mask) | (value & mask));
  return changed == old || _write8(reg, changed);
}


//  sense resistor in mOhm, 0 for the two voltages
uint8_t BQ25758::_shunt(uint8_t limit)
{
  if (limit == LIMIT_OUTPUT_CURRENT) return BQ25758_OUTPUT_SHUNT_MOHM;
  if (limit == LIMIT_INPUT_CURRENT)  return _inputShunt;
  return 0;
}


uint16_t BQ25758::_toRegister(uint8_t limit, uint16_t value)
{
  uint8_t shunt = _shunt(limit);
  uint16_t steps = shunt ? (uint16_t)((uint32_t)value * shunt / BQ25758_CURRENT_STEP_UV) : value / BQ25758_VOLTAGE_STEP_MV;
  return (uint16_t)(steps << 2);
}


uint16_t BQ25758::_fromRegister(uint8_t limit, uint16_t raw)
{
  uint8_t shunt = _shunt(limit);
  uint16_t steps = raw >> 2;
  return shunt ? (uint16_t)((uint32_t)steps * BQ25758_CURRENT_STEP_UV / shunt) : (uint16_t)(steps * BQ25758_VOLTAGE_STEP_MV);
}


uint16_t BQ25758::_lowest(uint8_t limit)
{
  switch (limit)
  {
    case LIMIT_OUTPUT_VOLTAGE: return BQ25758_MIN_OUTPUT_MV;
    //  4.4 V is right for both parts as long as the part is not known
    case LIMIT_INPUT_VOLTAGE:  return _part == BQ25758_PART_BQ25758 ? 4200 : 4400;
    default:                   return BQ25758_CURRENT_STEPS_MIN * BQ25758_CURRENT_STEP_UV / _shunt(limit);
  }
}


//  the lower of what the chip and what the board can take
uint16_t BQ25758::_highest(uint8_t limit)
{
  uint16_t chip = BQ25758_MAX_VOLTAGE_MV;
  uint16_t board = BQ25758_MAX_VOLTAGE_MV;
  switch (limit)
  {
    case LIMIT_OUTPUT_VOLTAGE:
      board = _maxOutputVoltage;
      break;
    case LIMIT_OUTPUT_CURRENT:
      chip  = (uint16_t)((uint32_t)BQ25758_CURRENT_STEPS_MAX * BQ25758_CURRENT_STEP_UV / _shunt(limit));
      board = _maxOutputCurrent;
      break;
    case LIMIT_INPUT_CURRENT:
      chip  = (uint16_t)((uint32_t)BQ25758_CURRENT_STEPS_MAX * BQ25758_CURRENT_STEP_UV / _shunt(limit));
      board = _maxInputCurrent;
      break;
  }
  return chip < board ? chip : board;
}


bool BQ25758::_inRange(uint8_t limit, uint16_t value)
{
  return value >= _lowest(limit) && value <= _highest(limit);
}


bool BQ25758::_writeLimit(uint8_t limit, uint16_t value)
{
  if (!_inRange(limit, value)) return _fail(BQ25758_ERR_PARAM);
  uint16_t raw = _toRegister(limit, value);
  _limits[limit] = 0;  //  unknown until the write succeeded
  if (!_write16((uint8_t)(BQ25758_OUTPUT_CURRENT + 2 * limit), raw)) return false;
  _limits[limit] = raw;
  return true;
}
