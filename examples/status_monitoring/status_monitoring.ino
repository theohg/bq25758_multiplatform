#include <Wire.h>
#include <bq25758.h>

//  Reads the chip without starting the converter: measurements, status and faults.
//  Wire the /CE pin of the chip to CE_PIN with a pull-up: the chip powers up enabled at 5 V.

#define CE_PIN                 6
#define MAX_OUTPUT_MV          20000
#define MAX_OUTPUT_MA          5000
#define MAX_INPUT_MA           5000
#define INPUT_SHUNT_MOHM       5

#if (defined(PICO_BOARD) || defined(PICO_RP2040) || defined(PICO_SDK_VERSION_MAJOR)) && !defined(ARDUINO)
#include "hardware/gpio.h"
void initBus()
{
  i2c_init(i2c0, 400000);
  gpio_set_function(4, GPIO_FUNC_I2C);
  gpio_set_function(5, GPIO_FUNC_I2C);
  gpio_pull_up(4);
  gpio_pull_up(5);
}
BQ25758 converter(i2c0, BQ25758_I2C_ADDR_DEFAULT, MAX_OUTPUT_MV, MAX_OUTPUT_MA, MAX_INPUT_MA, INPUT_SHUNT_MOHM);
#else
void initBus()
{
  Wire.begin();
}
BQ25758 converter(&Wire, BQ25758_I2C_ADDR_DEFAULT, MAX_OUTPUT_MV, MAX_OUTPUT_MA, MAX_INPUT_MA, INPUT_SHUNT_MOHM);
#endif

void setup()
{
  pinMode(CE_PIN, OUTPUT);
  digitalWrite(CE_PIN, HIGH);

  Serial.begin(115200);
  initBus();

  //  Monitoring only, so nothing has to feed the watchdog.
  if (!converter.init(BQ25758_WATCHDOG_OFF))
  {
    Serial.print("BQ25758 init failed, error=");
    Serial.println(converter.getLastError());
    return;
  }

  Serial.println(converter.getPart() == BQ25758_PART_BQ25758A ? "BQ25758A ready" : "BQ25758 ready");
}

void loop()
{
  bq25758_measurements_t values;
  bq25758_status_t status;
  bq25758_flags_t flags;
  if (!converter.readMeasurements(values) || !converter.readStatus(status) || !converter.readFlags(flags))
  {
    Serial.print("Read failed, error=");
    Serial.println(converter.getLastError());
    delay(1000);
    return;
  }

  Serial.print("Input: ");
  Serial.print(values.inputVoltage);
  Serial.print(" mV, ");
  Serial.print(values.inputCurrent);
  Serial.println(" mA");

  Serial.print("Output: ");
  Serial.print(values.outputVoltage);
  Serial.print(" mV, ");
  Serial.print(values.outputCurrent);
  Serial.println(" mA");

  Serial.print("Thermistor: ");
  Serial.print(values.thermistor, 1);
  Serial.println(" % of REGN");

  Serial.print("Input in range: ");
  Serial.println(status.powerGood ? "yes" : "no");

  if (status.faults != 0)
  {
    Serial.print("Faults now: 0x");
    Serial.println(status.faults, HEX);
  }
  if (flags.faults != 0)
  {
    Serial.print("Faults since the last read: 0x");
    Serial.println(flags.faults, HEX);
  }

  Serial.println("---");
  delay(1000);
}
