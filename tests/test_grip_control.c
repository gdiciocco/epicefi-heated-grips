#include "grip_control.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static void write_i16(uint8_t *bytes, int16_t value)
{
	uint16_t raw = (uint16_t)value;
	bytes[0] = (uint8_t)raw;
	bytes[1] = (uint8_t)(raw >> 8);
}

int main(void)
{
	uint8_t command_bytes[GRIP_CAN_DLC] = { 1, 0, 0, 0, 0, 0, 0, 0 };
	struct grip_command command = { 0 };
	write_i16(&command_bytes[2], 350);
	write_i16(&command_bytes[4], 420);
	assert(grip_decode_command(command_bytes, &command));
	assert(command.target_dc[0] == 350);
	assert(command.target_dc[1] == 420);

	write_i16(&command_bytes[2], 199);
	assert(!grip_decode_command(command_bytes, &command));
	write_i16(&command_bytes[2], 0);
	write_i16(&command_bytes[4], 451);
	assert(!grip_decode_command(command_bytes, &command));
	write_i16(&command_bytes[4], 0);
	command_bytes[1] = 1;
	assert(!grip_decode_command(command_bytes, &command));

	struct grip_status status = {
		.state = { GRIP_STATE_HEATING, GRIP_STATE_UNCALIBRATED },
		.temperature_dc = { 315, GRIP_TEMPERATURE_INVALID_DC },
	};
	uint8_t status_bytes[GRIP_CAN_DLC];
	grip_encode_status(&status, status_bytes);
	assert(status_bytes[0] == 1 && status_bytes[1] == GRIP_STATE_HEATING);
	assert(status_bytes[2] == GRIP_STATE_UNCALIBRATED && status_bytes[3] == 0);
	assert((int16_t)((uint16_t)status_bytes[4] | ((uint16_t)status_bytes[5] << 8)) == 315);
	assert((int16_t)((uint16_t)status_bytes[6] | ((uint16_t)status_bytes[7] << 8)) == -32768);

	struct grip_ntc_calibration calibration = { 10000.0f, 10000.0f, 3950.0f };
	float temperature = 0.0f;
	assert(grip_ntc_temperature_c(1877, 4095, 3600, 3300, &calibration, &temperature));
	assert(fabsf(temperature - 25.0f) < 0.1f);
	assert(!grip_ntc_temperature_c(2, 4095, 3600, 3300, &calibration, &temperature));
	assert(!grip_ntc_temperature_c(3740, 4095, 3600, 3300, &calibration, &temperature));
	calibration.resistance_at_25c_ohms = 0.0f;
	assert(!grip_ntc_temperature_c(1877, 4095, 3600, 3300, &calibration, &temperature));

	assert(grip_control_duty(20.0f, 35.0f) == 68);
	assert(grip_control_duty(34.0f, 35.0f) == 8);
	assert(grip_control_duty(35.0f, 35.0f) == 0);
	puts("grip control tests passed");
	return 0;
}
