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

static void command_frame(uint8_t bytes[GRIP_CAN_DLC], uint8_t action, int16_t left,
			  int16_t right, uint16_t token)
{
	bytes[0] = GRIP_CAN_VERSION;
	bytes[1] = action;
	write_i16(&bytes[2], left);
	write_i16(&bytes[4], right);
	bytes[6] = (uint8_t)token;
	bytes[7] = (uint8_t)(token >> 8);
}

int main(void)
{
	uint8_t command_bytes[GRIP_CAN_DLC];
	struct grip_command command = { 0 };
	command_frame(command_bytes, GRIP_ACTION_HEARTBEAT, 350, 420, 0);
	assert(grip_decode_command(command_bytes, &command));
	assert(command.action == GRIP_ACTION_HEARTBEAT && command.token == 0);
	assert(command.target_dc[0] == 350);
	assert(command.target_dc[1] == 420);

	write_i16(&command_bytes[2], 199);
	assert(!grip_decode_command(command_bytes, &command));
	write_i16(&command_bytes[2], 0);
	write_i16(&command_bytes[4], 451);
	assert(!grip_decode_command(command_bytes, &command));
	write_i16(&command_bytes[4], 0);
	command_frame(command_bytes, GRIP_ACTION_HEARTBEAT, 0, 0, 1);
	assert(!grip_decode_command(command_bytes, &command));
	command_frame(command_bytes, GRIP_ACTION_CYCLE, 0, 0, 42);
	assert(grip_decode_command(command_bytes, &command));
	command_bytes[0] = 1; /* v1 frames fail closed */
	assert(!grip_decode_command(command_bytes, &command));
	command_frame(command_bytes, GRIP_ACTION_CYCLE, 0, 0, 0);
	assert(!grip_decode_command(command_bytes, &command));
	command_frame(command_bytes, 3, 0, 0, 7);
	assert(!grip_decode_command(command_bytes, &command));
	assert(grip_level_target(450, 0) == 0);
	assert(grip_level_target(450, 1) == 262);
	assert(grip_level_target(450, 2) == 325);
	assert(grip_level_target(450, 3) == 387);
	assert(grip_level_target(450, 4) == 450);
	assert(grip_level_target(0, 4) == 0);
	assert(grip_level_target(451, 2) == 0);

	struct grip_status status = {
		.state = { GRIP_STATE_HEATING, GRIP_STATE_UNCALIBRATED },
		.temperature_dc = { 315, GRIP_TEMPERATURE_INVALID_DC },
	};
	uint8_t status_bytes[GRIP_CAN_DLC];
	status.level = 3;
	grip_encode_status(&status, status_bytes);
	assert(status_bytes[0] == 2 && status_bytes[1] == GRIP_STATE_HEATING);
	assert(status_bytes[2] == GRIP_STATE_UNCALIBRATED && status_bytes[3] == 3);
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

	struct grip_button button = { 0 };
	bool turn_off = false;
	/* Held at boot cannot activate; it must first be released and re-armed. */
	assert(!grip_button_update(&button, true, 0, true, &turn_off));
	assert(!grip_button_update(&button, true, 700, true, &turn_off));
	assert(!grip_button_update(&button, false, 710, true, &turn_off));
	assert(!grip_button_update(&button, false, 745, true, &turn_off));
	/* Debounced short press cycles only on release; bounce is ignored. */
	assert(!grip_button_update(&button, true, 800, true, &turn_off));
	assert(!grip_button_update(&button, false, 810, true, &turn_off));
	assert(!grip_button_update(&button, true, 815, true, &turn_off));
	assert(!grip_button_update(&button, true, 850, true, &turn_off));
	assert(!grip_button_update(&button, false, 900, true, &turn_off));
	assert(grip_button_update(&button, false, 935, true, &turn_off) && !turn_off);
	/* A sustained press switches off at the threshold and never cycles at release. */
	assert(!grip_button_update(&button, true, 1000, true, &turn_off));
	assert(!grip_button_update(&button, true, 1035, true, &turn_off));
	assert(grip_button_update(&button, true, 1685, true, &turn_off) && turn_off);
	assert(!grip_button_update(&button, false, 1700, true, &turn_off));
	assert(!grip_button_update(&button, false, 1735, true, &turn_off));
	/* Lease loss while held disarms it; a fresh lease cannot turn it back on. */
	assert(!grip_button_update(&button, true, 1800, true, &turn_off));
	assert(!grip_button_update(&button, true, 1835, true, &turn_off));
	assert(!grip_button_update(&button, true, 1840, false, &turn_off));
	assert(!grip_button_update(&button, true, 1900, true, &turn_off));
	assert(!grip_button_update(&button, false, 1920, true, &turn_off));
	assert(!grip_button_update(&button, false, 1955, true, &turn_off));
	puts("grip control tests passed");
	return 0;
}
