#ifndef GRIP_CONFIG_H
#define GRIP_CONFIG_H

/* Electrical design uses a 10 kOhm pull-up resistor. Set per-NTC values only
 * after measuring each installed thermistor. Zero disables that channel.
 */
#define GRIP_NTC_SERIES_OHMS 10000.0f
#define GRIP_DIVIDER_SUPPLY_MV 3300
#define GRIP_ADC_FULL_SCALE_MV 3600
#define GRIP_LEFT_NTC_R25_OHMS 0.0f
#define GRIP_LEFT_NTC_BETA_K 0.0f
#define GRIP_RIGHT_NTC_R25_OHMS 0.0f
#define GRIP_RIGHT_NTC_BETA_K 0.0f

#define GRIP_SAMPLE_INTERVAL_MS 100
#define GRIP_PWM_OFF_SETTLE_MS 5
#define GRIP_PWM_PERIOD_US 10000
#define GRIP_COMMAND_TIMEOUT_MS 750
#define GRIP_OVERTEMP_C 60.0f
#define GRIP_HEATING_INTENT_MARGIN_C 0.8f
#define GRIP_PWM_FREQUENCY_HZ 100

#endif
