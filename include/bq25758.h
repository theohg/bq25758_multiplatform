/**
 * @file bq25758.h
 * @brief Driver class for the TI BQ25758 and BQ25758A bidirectional buck-boost controllers.
 *
 * Both parts have the same registers. They differ in the part number, in the lowest input
 * voltage and in the input sense resistor their datasheets assume, see the constructor.
 *
 * Reference: BQ25758 datasheet (SLUSET4) and BQ25758A datasheet (SLUSFO4).
 *
 * @see https://www.ti.com/product/BQ25758
 * @see https://www.ti.com/product/BQ25758A
 * @copyright Copyright (c) 2026 Theo Heng
 * @license MIT License. See LICENSE file for details.
 */

#pragma once
#include "bq25758_platform_i2c.h"

#define BQ25758_LIB_VERSION          ("0.9.0")

#define BQ25758_I2C_ADDR_DEFAULT     0x6B

//  returned by getLastError()
#define BQ25758_OK                   0
#define BQ25758_ERR_I2C              1   //  no answer, or a transfer that broke off
#define BQ25758_ERR_HANDLE           2   //  bus handle is NULL
#define BQ25758_ERR_PARAM            3   //  value out of range, nothing was written
#define BQ25758_ERR_DEVICE           4   //  another part answered at this address
#define BQ25758_ERR_LIMITS           5   //  limits never set, or lost by the chip

//  limits of the chip itself. The output sense resistor is always 5 mOhm.
#define BQ25758_MIN_OUTPUT_MA        400
#define BQ25758_MAX_OUTPUT_MA        20000
#define BQ25758_MIN_OUTPUT_MV        3300
#define BQ25758_MAX_VOLTAGE_MV       60000

//  faults, in getFaults() and bq25758_status_t, and in bq25758_flags_t
#define BQ25758_FAULT_INPUT_UV       0x80
#define BQ25758_FAULT_INPUT_OV       0x40
#define BQ25758_FAULT_OUTPUT_OC      0x20
#define BQ25758_FAULT_OUTPUT_OV      0x10
#define BQ25758_FAULT_OVERTEMP       0x08
#define BQ25758_FAULT_DRIVE_SUPPLY   0x02
#define BQ25758_FAULT_ALL            0xFA

//  other events, in bq25758_flags_t and setInterrupts()
#define BQ25758_EVENT_ADC_DONE       0x0080
#define BQ25758_EVENT_INPUT_CURRENT  0x0040
#define BQ25758_EVENT_INPUT_VOLTAGE  0x0020
#define BQ25758_EVENT_WATCHDOG       0x0008
#define BQ25758_EVENT_CONVERTER      0x0001
#define BQ25758_EVENT_POWER_GOOD     0x8000
#define BQ25758_EVENT_THERMISTOR     0x1000
#define BQ25758_EVENT_REVERSE        0x0800
#define BQ25758_EVENT_SYNC           0x0200
#define BQ25758_EVENT_ALL            0x9AE9


//  for getPart()
enum bq25758_part_enum {
  BQ25758_PART_UNKNOWN  = 0,
  BQ25758_PART_BQ25758  = 1,  //  input from 4.2 V
  BQ25758_PART_BQ25758A = 2   //  input from 4.4 V
};

//  for init() and setWatchdog()
enum bq25758_watchdog_enum {
  BQ25758_WATCHDOG_OFF  = 0,
  BQ25758_WATCHDOG_40S  = 1,
  BQ25758_WATCHDOG_80S  = 2,
  BQ25758_WATCHDOG_160S = 3
};

//  for configureADC(). Time per channel, five channels in a full round.
enum bq25758_adc_mode_enum {
  BQ25758_ADC_OFF        = 0,
  BQ25758_ADC_CONTINUOUS = 1,
  BQ25758_ADC_ONE_SHOT   = 2
};
enum bq25758_adc_resolution_enum {
  BQ25758_ADC_15_BIT = 0,    //  24 ms
  BQ25758_ADC_14_BIT = 1,    //  12 ms
  BQ25758_ADC_13_BIT = 2     //   6 ms
};

//  for setADCChannels(), can be combined
enum bq25758_adc_channel_enum {
  BQ25758_ADC_INPUT_CURRENT  = 0x80,
  BQ25758_ADC_OUTPUT_CURRENT = 0x40,
  BQ25758_ADC_INPUT_VOLTAGE  = 0x20,
  BQ25758_ADC_OUTPUT_VOLTAGE = 0x10,
  BQ25758_ADC_THERMISTOR     = 0x04,
  BQ25758_ADC_ALL            = 0xF4
};

//  what the converter does, in bq25758_status_t
enum bq25758_converter_enum {
  BQ25758_NOT_SWITCHING    = 0,
  BQ25758_CONSTANT_CURRENT = 1,
  BQ25758_CONSTANT_VOLTAGE = 2,
  BQ25758_UNKNOWN_STATE    = 3
};

//  thermistor zone, in bq25758_status_t
enum bq25758_thermistor_enum {
  BQ25758_THERMISTOR_NORMAL = 0,
  BQ25758_THERMISTOR_WARM   = 1,
  BQ25758_THERMISTOR_COOL   = 2,
  BQ25758_THERMISTOR_COLD   = 3,
  BQ25758_THERMISTOR_HOT    = 4
};

//  for setGateStrength()
enum bq25758_gate_enum {
  BQ25758_GATE_FASTEST = 0,
  BQ25758_GATE_FASTER  = 1,
  BQ25758_GATE_SLOWER  = 2,
  BQ25758_GATE_SLOWEST = 3
};

//  for setDeadTime()
enum bq25758_dead_time_enum {
  BQ25758_DEAD_TIME_45_NS  = 0,
  BQ25758_DEAD_TIME_75_NS  = 1,
  BQ25758_DEAD_TIME_105_NS = 2,
  BQ25758_DEAD_TIME_135_NS = 3
};

//  for setReverseOutputCurrentLimit()
enum bq25758_reverse_current_enum {
  BQ25758_REVERSE_20A = 0,
  BQ25758_REVERSE_15A = 1,
  BQ25758_REVERSE_10A = 2,
  BQ25758_REVERSE_5A  = 3
};


struct bq25758_limits_t {
  uint16_t outputVoltage;     //  mV, regulated output voltage
  uint16_t outputCurrent;     //  mA, most the output may deliver
  uint16_t inputCurrent;      //  mA, most to take from the input
  uint16_t inputVoltage;      //  mV, take less current when the input falls to this
};

struct bq25758_measurements_t {
  int32_t  inputCurrent;      //  mA, negative in reverse mode
  int32_t  outputCurrent;     //  mA, negative in reverse mode
  uint16_t inputVoltage;      //  mV
  uint16_t outputVoltage;     //  mV
  float    thermistor;        //  % of REGN on the TS pin
};

struct bq25758_status_t {
  bq25758_converter_enum  converter;
  bq25758_thermistor_enum thermistor;
  bool    powerGood;          //  input voltage in range and not in HIZ
  bool    inputCurrentLimit;  //  the input current limit is active
  bool    inputVoltageLimit;  //  the input voltage limit is active
  bool    watchdogExpired;    //  also true after power-up, until the first write
  bool    adcDone;            //  one-shot mode only
  bool    reverse;
  uint8_t faults;             //  BQ25758_FAULT_..., true right now
};

struct bq25758_flags_t {
  uint16_t events;            //  BQ25758_EVENT_..., since the last read
  uint8_t  faults;            //  BQ25758_FAULT_..., since the last read
};


class BQ25758
{
public:
  /**
   * @brief Constructor. The three maximum values describe the board: a setting above
   *        them is refused instead of being written.
   * @param bus Platform-specific I2C bus handle
   * @param address 7-bit I2C address
   * @param maxOutputVoltage [mV] up to 60000
   * @param maxOutputCurrent [mA] up to 20000
   * @param maxInputCurrent [mA] up to 20000 with 5 mOhm, 50000 with 2 mOhm
   * @param inputShunt [mOhm] resistor between ACP and ACN, 2 to 10. The BQ25758 datasheet
   *        uses 2, the BQ25758A datasheet 5. A wrong value scales every input current.
   */
  BQ25758(bus_handle_t bus, uint8_t address, uint16_t maxOutputVoltage, uint16_t maxOutputCurrent, uint16_t maxInputCurrent, uint8_t inputShunt);

  /**
   * @brief Check the part and bring it to a known state: converter off, limits to be set
   *        again, bypass, overload and reverse mode off, ADC running continuously, and
   *        old flags cleared.
   *
   * The chip powers up with the converter ENABLED at 5 V. Hold the /CE pin high until
   * this function has returned true.
   *
   * @param watchdog The chip turns the converter off when resetWatchdog() is not called
   *        for this long.
   */
  bool     init(bq25758_watchdog_enum watchdog = BQ25758_WATCHDOG_40S);
  /** @brief True when a BQ25758 or BQ25758A answers. */
  bool     isConnected();
  /** @brief Which of the two it is, known after init() or isConnected(). */
  bq25758_part_enum getPart();
  uint8_t  getAddress();
  uint8_t  getRevision();
  /** @brief Registers back to their power-up values: 5 V and converter ENABLED, see init(). */
  bool     reset();

  //
  //  LIMITS
  //  Values are rounded down to the step of the chip. Out of range: false, nothing written.
  //
  bool     setLimits(const bq25758_limits_t& limits);  //  all four in one transfer
  bool     getLimits(bq25758_limits_t& limits);        //  read back from the chip
  bool     setOutputVoltage(uint16_t millivolts);       //  20 mV steps
  bool     setOutputCurrentLimit(uint16_t milliamps);   //  50 mA steps
  bool     setInputCurrentLimit(uint16_t milliamps);    //  50 mA steps with 5 mOhm, 125 with 2
  bool     setInputVoltageLimit(uint16_t millivolts);   //  20 mV steps
  /**
   * @brief True when the chip still holds the limits that were written last. A supply dip
   *        resets them to 5 V and full current, an expired watchdog the output current to 20 A.
   */
  bool     limitsIntact();

  //
  //  CONVERTER
  //
  /** @brief Start converting. Refused until all limits are set and the chip still holds them. */
  bool     enableConverter();
  bool     disableConverter();
  /** @brief State of the enable bit. The /CE pin can still keep the converter off. */
  bool     isConverterEnabled();
  bool     setHighImpedance(bool enable);
  /** @brief Connect input and output directly. Above the output current limit the chip goes to HIZ. */
  bool     setBypassMode(bool enable);
  /** @brief Skip pulses at light load: more efficient, more ripple. */
  bool     setPFM(bool enable);
  bool     setFastTransient(bool enable);
  /**
   * @brief Allow short overloads above both current limits.
   * @param doubleCurrent 2 x the limit instead of 1.5 x
   * @param longPulse 50 ms instead of 25 ms
   * @param threeLevels allow the maximum current at the start of the pulse
   * @param limitRate allow the next pulse only after a fixed time
   */
  bool     setOverloadMode(bool enable, bool doubleCurrent = false, bool longPulse = false, bool threeLevels = false, bool limitRate = false);

  //
  //  WATCHDOG
  //
  bool     setWatchdog(bq25758_watchdog_enum watchdog);
  bool     resetWatchdog();
  /** @brief true: converter off when the watchdog expires (set by init()). false: it runs on. */
  bool     setWatchdogStopsConverter(bool enable);

  //
  //  MEASUREMENTS
  //  The single getters return 0 when the read failed, check getLastError().
  //
  bool     configureADC(bq25758_adc_mode_enum mode, bq25758_adc_resolution_enum resolution = BQ25758_ADC_15_BIT, bool average = false);
  bool     setADCChannels(uint8_t channels = BQ25758_ADC_ALL);
  bool     readMeasurements(bq25758_measurements_t& values);
  uint16_t getInputVoltage();       //  mV
  int32_t  getInputCurrent();       //  mA
  uint16_t getOutputVoltage();      //  mV
  int32_t  getOutputCurrent();      //  mA
  float    getThermistorPercent();  //  % of REGN

  //
  //  STATUS
  //
  bool     readStatus(bq25758_status_t& status);
  /** @brief What happened since the last call. Reading clears the flags in the chip. */
  bool     readFlags(bq25758_flags_t& flags);
  /** @brief BQ25758_FAULT_..., or BQ25758_FAULT_ALL when the chip does not answer. */
  uint8_t  getFaults();
  /** @brief Choose what pulses the INT pin. */
  bool     setInterrupts(uint16_t events = BQ25758_EVENT_ALL, uint8_t faults = BQ25758_FAULT_ALL);

  //
  //  PINS AND GATE DRIVE
  //
  /** @brief false: the chip ignores /CE and the converter follows the enable bit alone. */
  bool     setCEPin(bool enable);
  /** @brief Hardware current limits on the IOUT and IIN pins. The lower of pin and register counts. */
  bool     setCurrentLimitPins(bool output, bool input);
  bool     setStatusPins(bool powerGood, bool stat);
  bool     setGateStrength(bq25758_gate_enum buckHigh, bq25758_gate_enum buckLow, bq25758_gate_enum boostHigh, bq25758_gate_enum boostLow);
  bool     setDeadTime(bq25758_dead_time_enum buck, bq25758_dead_time_enum boost);

  //
  //  DISCHARGE, about 16 mA each
  //
  bool     setInputLoad(bool enable);
  /** @brief The output current reading is not valid while this load is on. */
  bool     setOutputLoad(bool enable);

  //
  //  REVERSE MODE, from the output to the input
  //
  bool     setReverseMode(bool enable);
  bool     setReverseVoltage(uint16_t millivolts);          //  regulated on the input side
  bool     setReverseCurrentLimit(uint16_t milliamps);      //  on the input side
  bool     setReverseOutputCurrentLimit(bq25758_reverse_current_enum limit);

  /** @brief BQ25758_OK or BQ25758_ERR_... of the last call. */
  int      getLastError();

private:
  bool     _read(uint8_t reg, uint8_t* buffer, uint8_t length);
  bool     _write(uint8_t reg, const uint8_t* buffer, uint8_t length);
  bool     _write8(uint8_t reg, uint8_t value);
  bool     _write16(uint8_t reg, uint16_t value);
  uint16_t _read16(uint8_t reg);
  bool     _modify(uint8_t reg, uint8_t mask, uint8_t value);
  uint8_t  _shunt(uint8_t limit);
  uint16_t _toRegister(uint8_t limit, uint16_t value);
  uint16_t _fromRegister(uint8_t limit, uint16_t raw);
  uint16_t _lowest(uint8_t limit);
  uint16_t _highest(uint8_t limit);
  bool     _inRange(uint8_t limit, uint16_t value);
  bool     _writeLimit(uint8_t limit, uint16_t value);
  int32_t  _inputCurrentFrom(uint16_t raw);
  bool     _fail(int error);

  bus_handle_t _bus;
  uint8_t  _address;
  uint16_t _maxOutputVoltage;
  uint16_t _maxOutputCurrent;
  uint16_t _maxInputCurrent;
  uint8_t  _inputShunt;
  bq25758_part_enum _part;
  uint16_t _limits[4];     //  register values as written, 0 = not set since init()
  int      _error;
};
