#ifndef GRIP_CONTROL_H
#define GRIP_CONTROL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GRIP_CAN_COMMAND_ID 0x6C0u
#define GRIP_CAN_STATUS_ID 0x6C1u
#define GRIP_CAN_DLC 8u
#define GRIP_CAN_VERSION 1u
#define GRIP_TARGET_OFF 0
#define GRIP_TARGET_MIN_DC 200
#define GRIP_TARGET_MAX_DC 450
#define GRIP_TEMPERATURE_INVALID_DC (-32768)

enum grip_state {
	GRIP_STATE_OFF = 0,
	GRIP_STATE_IDLE = 1,
	GRIP_STATE_HEATING = 2,
	GRIP_STATE_UNCALIBRATED = 3,
	GRIP_STATE_SENSOR_FAULT = 4,
	GRIP_STATE_OVERTEMP = 5,
	GRIP_STATE_COMMAND_TIMEOUT = 6,
	GRIP_STATE_CONTROLLER_FAULT = 7,
};

struct grip_command {
	int16_t target_dc[2];
};

struct grip_status {
	uint8_t state[2];
	int16_t temperature_dc[2];
};

struct grip_ntc_calibration {
	float series_resistance_ohms;
	float resistance_at_25c_ohms;
	float beta_kelvin;
};

bool grip_decode_command(const uint8_t data[GRIP_CAN_DLC], struct grip_command *command);
void grip_encode_status(const struct grip_status *status, uint8_t data[GRIP_CAN_DLC]);
bool grip_ntc_temperature_c(uint16_t adc_raw, uint16_t adc_full_scale,
			    uint16_t adc_full_scale_mv, uint16_t divider_supply_mv,
			    const struct grip_ntc_calibration *calibration, float *temperature_c);
uint8_t grip_control_duty(float temperature_c, float target_c);

#endif
