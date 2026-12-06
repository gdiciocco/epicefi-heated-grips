#include "grip_control.h"

#include <math.h>

static int16_t read_i16_le(const uint8_t *bytes)
{
	uint16_t value = (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
	return (int16_t)value;
}

static void write_i16_le(uint8_t *bytes, int16_t value)
{
	uint16_t raw = (uint16_t)value;
	bytes[0] = (uint8_t)raw;
	bytes[1] = (uint8_t)(raw >> 8);
}

bool grip_decode_command(const uint8_t data[GRIP_CAN_DLC], struct grip_command *command)
{
	if (data == NULL || command == NULL || data[0] != GRIP_CAN_VERSION || data[1] != 0 ||
	    data[6] != 0 || data[7] != 0) {
		return false;
	}

	int16_t targets[2] = { read_i16_le(&data[2]), read_i16_le(&data[4]) };
	for (unsigned int i = 0; i < 2; i++) {
		if (targets[i] != GRIP_TARGET_OFF &&
		    (targets[i] < GRIP_TARGET_MIN_DC || targets[i] > GRIP_TARGET_MAX_DC)) {
			return false;
		}
	}

	command->target_dc[0] = targets[0];
	command->target_dc[1] = targets[1];
	return true;
}

void grip_encode_status(const struct grip_status *status, uint8_t data[GRIP_CAN_DLC])
{
	data[0] = GRIP_CAN_VERSION;
	data[1] = status->state[0];
	data[2] = status->state[1];
	data[3] = 0;
	write_i16_le(&data[4], status->temperature_dc[0]);
	write_i16_le(&data[6], status->temperature_dc[1]);
}

bool grip_ntc_temperature_c(uint16_t adc_raw, uint16_t adc_full_scale,
			    uint16_t adc_full_scale_mv, uint16_t divider_supply_mv,
			    const struct grip_ntc_calibration *calibration, float *temperature_c)
{
	if (calibration == NULL || temperature_c == NULL || adc_full_scale == 0 ||
	    adc_full_scale_mv == 0 || divider_supply_mv == 0 ||
	    !isfinite(calibration->series_resistance_ohms) || calibration->series_resistance_ohms <= 0.0f ||
	    !isfinite(calibration->resistance_at_25c_ohms) || calibration->resistance_at_25c_ohms <= 0.0f ||
	    !isfinite(calibration->beta_kelvin) || calibration->beta_kelvin <= 0.0f ||
	    adc_raw < 8 || adc_raw > adc_full_scale - 8 || adc_raw >= adc_full_scale) {
		return false;
	}

	/* Divider is 3.3 V -> series resistor -> ADC -> NTC -> GND. */
	float adc_voltage_mv = (float)adc_raw * (float)adc_full_scale_mv /
			(float)adc_full_scale;
	if (adc_voltage_mv >= (float)divider_supply_mv * 0.99f) {
		return false;
	}
	float resistance = calibration->series_resistance_ohms * adc_voltage_mv /
			    ((float)divider_supply_mv - adc_voltage_mv);
	float inverse_kelvin = (1.0f / 298.15f) +
			       logf(resistance / calibration->resistance_at_25c_ohms) /
				       calibration->beta_kelvin;
	float result = (1.0f / inverse_kelvin) - 273.15f;
	if (!isfinite(result) || result < -40.0f || result > 125.0f) {
		return false;
	}

	*temperature_c = result;
	return true;
}

uint8_t grip_control_duty(float temperature_c, float target_c)
{
	/* Linear proportional control, limited for 28 W / 12 V heaters on 14.4 V. */
	const float proportional_percent_per_c = 8.0f;
	const float maximum_duty_percent = 68.0f;
	float error = target_c - temperature_c;
	if (error <= 0.0f) {
		return 0;
	}
	float duty = error * proportional_percent_per_c;
	if (duty > maximum_duty_percent) {
		duty = maximum_duty_percent;
	}
	return (uint8_t)(duty + 0.5f);
}
