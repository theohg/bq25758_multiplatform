#include <Wire.h>
#include <bq25758.h>

//  Regulates 12 V and prints what the converter does.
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

  if (!converter.init(BQ25758_WATCHDOG_40S))
  {
    Serial.print("BQ25758 init failed, error=");
    Serial.println(converter.getLastError());
    return;
  }

  bq25758_limits_t limits;
  limits.outputVoltage = 12000;
  limits.outputCurrent = 2000;
  limits.inputCurrent  = 3000;
  limits.inputVoltage  = 4400;
  if (!converter.setLimits(limits) || !converter.enableConverter())
  {
    Serial.print("Converter not started, error=");
    Serial.println(converter.getLastError());
    return;
  }

  digitalWrite(CE_PIN, LOW);
  Serial.println("BQ25758 output on");
}

void loop()
{
  //  Without this call the chip turns the converter off after 40 s.
  converter.resetWatchdog();

  //  After a supply dip the chip is back at its own defaults: stop and set it up again.
  if (!converter.limitsIntact())
  {
    digitalWrite(CE_PIN, HIGH);
    Serial.print("Converter stopped, error=");
    Serial.println(converter.getLastError());
    delay(1000);
    return;
  }

  bq25758_measurements_t values;
  if (converter.readMeasurements(values))
  {
    Serial.print("Output: ");
    Serial.print(values.outputVoltage);
    Serial.print(" mV, ");
    Serial.print(values.outputCurrent);
    Serial.println(" mA");
  }
  delay(1000);
}
