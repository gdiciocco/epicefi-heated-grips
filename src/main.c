#include <zephyr/device.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/can.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <errno.h>
#include <math.h>

#include "grip_config.h"
#include "grip_control.h"

LOG_MODULE_REGISTER(grip_controller, LOG_LEVEL_INF);

#define GRIPS_NODE DT_PATH(zephyr_user)
#define GRIP_PWM_PERIOD PWM_HZ(GRIP_PWM_FREQUENCY_HZ)
#define ADC_FULL_SCALE 4095
#define ADC_SAMPLE_COUNT 4
#define CAN_RX_QUEUE_LENGTH 8

static const struct adc_dt_spec adc_left = ADC_DT_SPEC_GET_BY_IDX(GRIPS_NODE, 0);
static const struct adc_dt_spec adc_right = ADC_DT_SPEC_GET_BY_IDX(GRIPS_NODE, 1);
static const struct pwm_dt_spec pwm_left = PWM_DT_SPEC_GET(DT_ALIAS(grip_left_pwm));
static const struct pwm_dt_spec pwm_right = PWM_DT_SPEC_GET(DT_ALIAS(grip_right_pwm));
static const struct device *const can_dev = DEVICE_DT_GET(DT_NODELABEL(can0));
static const struct device *const watchdog_dev = DEVICE_DT_GET(DT_ALIAS(watchdog0));
static const struct gpio_dt_spec level_button = GPIO_DT_SPEC_GET(GRIPS_NODE, grip_button_gpios);

struct received_command {
	struct grip_command command;
	int64_t received_at_ms;
};

K_MSGQ_DEFINE(can_rx_queue, sizeof(struct received_command), CAN_RX_QUEUE_LENGTH, 8);

static const struct grip_ntc_calibration ntc_calibration[2] = {
	{ GRIP_NTC_SERIES_OHMS, GRIP_LEFT_NTC_R25_OHMS, GRIP_LEFT_NTC_BETA_K },
	{ GRIP_NTC_SERIES_OHMS, GRIP_RIGHT_NTC_R25_OHMS, GRIP_RIGHT_NTC_BETA_K },
};

static void can_tx_complete(const struct device *dev, int error, void *user_data)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(user_data);
	if (error != 0) {
		LOG_WRN("CAN transmission failed: %d", error);
	}
}

static int sample_adc(const struct adc_dt_spec *spec, uint16_t *result)
{
	int16_t readings[ADC_SAMPLE_COUNT] = { 0 };
	struct adc_sequence sequence = {
		.buffer = readings,
		.buffer_size = sizeof(readings),
	};
	int error = adc_sequence_init_dt(spec, &sequence);
	if (error != 0) {
		return error;
	}
	struct adc_sequence_options options = {
		.extra_samplings = ADC_SAMPLE_COUNT - 1,
		.interval_us = 100,
	};
	sequence.options = &options;

	error = adc_read_dt(spec, &sequence);
	if (error != 0) {
		return error;
	}

	/* Throw away the first conversion after the PWM pause, then average the rest. */
	int32_t sum = readings[1] + readings[2] + readings[3];
	int32_t average = sum / (ADC_SAMPLE_COUNT - 1);
	if (average < 0 || average > ADC_FULL_SCALE) {
		return -ERANGE;
	}
	*result = (uint16_t)average;
	return 0;
}

static bool update_temperature(unsigned int channel, float *temperature_c, uint16_t *raw)
{
	const struct adc_dt_spec *adc = channel == 0 ? &adc_left : &adc_right;
	if (sample_adc(adc, raw) != 0) {
		return false;
	}
	return grip_ntc_temperature_c(*raw, ADC_FULL_SCALE, GRIP_ADC_FULL_SCALE_MV,
				      GRIP_DIVIDER_SUPPLY_MV, &ntc_calibration[channel], temperature_c);
}

static int set_heater_pwm(const struct pwm_dt_spec *spec, uint8_t duty_percent)
{
	uint32_t pulse = (GRIP_PWM_PERIOD * duty_percent) / 100u;
	return pwm_set_dt(spec, GRIP_PWM_PERIOD, pulse);
}

static bool heaters_off(void)
{
	int left_error = set_heater_pwm(&pwm_left, 0);
	int right_error = set_heater_pwm(&pwm_right, 0);
	return left_error == 0 && right_error == 0;
}

static int send_status(const struct grip_status *status)
{
	struct can_frame frame = {
		.id = GRIP_CAN_STATUS_ID,
		.dlc = GRIP_CAN_DLC,
		.flags = 0,
	};
	grip_encode_status(status, frame.data);
	/* Async send avoids blocking the watchdog when an unplugged bus cannot ACK. */
	return can_send(can_dev, &frame, K_NO_WAIT, can_tx_complete, NULL);
}

static void receive_command(const struct device *dev, struct can_frame *frame, void *user_data)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(user_data);
	struct received_command rx = { .received_at_ms = k_uptime_get() };
	if (frame->id == GRIP_CAN_COMMAND_ID && frame->flags == 0 &&
	    frame->dlc == GRIP_CAN_DLC && grip_decode_command(frame->data, &rx.command)) {
		(void)k_msgq_put(&can_rx_queue, &rx, K_NO_WAIT);
	}
}

static bool bus_active(void)
{
	enum can_state state;
	return can_get_state(can_dev, &state, NULL) == 0 && state == CAN_STATE_ERROR_ACTIVE;
}

static int init_adc(const struct adc_dt_spec *spec)
{
	if (!adc_is_ready_dt(spec)) {
		return -ENODEV;
	}
	return adc_channel_setup_dt(spec);
}

static int init_watchdog(int *watchdog_channel)
{
	if (!device_is_ready(watchdog_dev)) {
		return -ENODEV;
	}
	struct wdt_timeout_cfg config = {
		.window = { .min = 0, .max = 2000 },
		.callback = NULL,
		.flags = WDT_FLAG_RESET_SOC,
	};
	int channel = wdt_install_timeout(watchdog_dev, &config);
	if (channel < 0) {
		return channel;
	}
	int error = wdt_setup(watchdog_dev, 0);
	if (error == 0) {
		*watchdog_channel = channel;
	}
	return error;
}

struct grip_controls {
	struct received_command target;
	struct grip_button button;
	bool have_heartbeat;
	bool bus_was_active;
	uint8_t level;
	uint16_t last_action_token;
};

static bool heartbeat_fresh(const struct grip_controls *controls, int64_t now_ms)
{
	return controls->have_heartbeat && now_ms - controls->target.received_at_ms < GRIP_COMMAND_TIMEOUT_MS;
}

static bool grip_caps_enabled(const struct grip_controls *controls)
{
	return controls->target.command.target_dc[0] != 0 || controls->target.command.target_dc[1] != 0;
}

static void reset_selector(struct grip_controls *controls)
{
	controls->level = 0;
	controls->last_action_token = 0;
	controls->button.armed = false;
}

static bool update_controls(struct grip_controls *controls)
{
	bool can_ready = bus_active();
	if (!can_ready || !controls->bus_was_active) {
		controls->have_heartbeat = false;
		reset_selector(controls);
		k_msgq_purge(&can_rx_queue);
	} else {
		for (unsigned int i = 0; i < CAN_RX_QUEUE_LENGTH; ++i) {
			struct received_command incoming;
			if (k_msgq_get(&can_rx_queue, &incoming, K_NO_WAIT) != 0) {
				break;
			}
			bool was_fresh = heartbeat_fresh(controls, incoming.received_at_ms);
			if (incoming.command.action == GRIP_ACTION_HEARTBEAT) {
				controls->target = incoming;
				controls->have_heartbeat = true;
				/* A fresh heartbeat after a lease gap starts with the selector off. */
				if (!was_fresh || !grip_caps_enabled(controls)) {
					reset_selector(controls);
				}
			} else if (incoming.command.token != controls->last_action_token) {
				if (incoming.command.action == GRIP_ACTION_OFF) {
					controls->level = 0;
					controls->last_action_token = incoming.command.token;
				} else if (was_fresh && grip_caps_enabled(controls)) {
					controls->level = (controls->level + 1u) % 5u;
					controls->last_action_token = incoming.command.token;
				}
			}
		}
	}
	controls->bus_was_active = can_ready;

	int64_t now = k_uptime_get();
	bool lease_fresh = heartbeat_fresh(controls, now);
	if (!lease_fresh) {
		controls->have_heartbeat = false;
		reset_selector(controls);
	}
	const bool allowed = can_ready && lease_fresh && grip_caps_enabled(controls);
	int button_value = gpio_pin_get_dt(&level_button);
	if (button_value < 0) {
		controls->button = (struct grip_button){ 0 };
	} else {
		bool turn_off;
		if (grip_button_update(&controls->button, button_value != 0, now, allowed, &turn_off)) {
			controls->level = turn_off ? 0 : (controls->level + 1u) % 5u;
		}
	}
	if (!allowed || controls->level == 0) {
		(void)heaters_off();
	}
	return can_ready;
}

int main(void)
{
	bool pwm_ready = device_is_ready(pwm_left.dev) && device_is_ready(pwm_right.dev);
	if (!pwm_ready || !heaters_off() || !device_is_ready(can_dev) || init_adc(&adc_left) != 0 ||
	    init_adc(&adc_right) != 0) {
		LOG_ERR("Required CAN, PWM, or ADC device is not ready");
		return 0;
	}

	int watchdog_channel = -1;
	if (init_watchdog(&watchdog_channel) != 0) {
		LOG_ERR("Watchdog initialization failed");
		return 0;
	}
	if (!gpio_is_ready_dt(&level_button) || gpio_pin_configure_dt(&level_button, GPIO_INPUT) != 0) {
		LOG_ERR("Grip level button initialization failed");
		return 0;
	}

	struct can_filter command_filter = {
		.id = GRIP_CAN_COMMAND_ID,
		.mask = CAN_STD_ID_MASK,
		.flags = 0,
	};
	if (can_start(can_dev) != 0 || can_add_rx_filter(can_dev, receive_command, NULL, &command_filter) < 0) {
		LOG_ERR("CAN controller initialization failed");
		return 0;
	}

	struct grip_controls controls = { .bus_was_active = true };
	int64_t last_adc_log_ms = 0;
	uint16_t raw_adc[2] = { 0, 0 };

	while (true) {
		int64_t next_sample_ms = k_uptime_get() + GRIP_SAMPLE_INTERVAL_MS;
		(void)update_controls(&controls);

		/* Allow one PWM period to elapse before starting the analog settling time. */
		if (!heaters_off()) {
			struct grip_status fault_status = {
				.state = { GRIP_STATE_CONTROLLER_FAULT, GRIP_STATE_CONTROLLER_FAULT },
				.temperature_dc = { GRIP_TEMPERATURE_INVALID_DC, GRIP_TEMPERATURE_INVALID_DC },
			};
			if (controls.bus_was_active) {
				(void)send_status(&fault_status);
			}
			/* A failed attempt to turn PWM off must not keep the watchdog alive. */
			k_sleep(K_TIMEOUT_ABS_MS(next_sample_ms));
			continue;
		}
		k_sleep(K_USEC(GRIP_PWM_PERIOD_US + GRIP_PWM_OFF_SETTLE_MS * 1000));

		float temperature_c[2];
		bool valid[2] = {
			update_temperature(0, &temperature_c[0], &raw_adc[0]),
			update_temperature(1, &temperature_c[1], &raw_adc[1]),
		};
		/* Check for a level change or lease expiry before restoring either PWM. */
		bool can_ready = update_controls(&controls);
		int64_t now = k_uptime_get();
		bool command_fresh = heartbeat_fresh(&controls, now);
		struct grip_status status = {
			.state = { GRIP_STATE_OFF, GRIP_STATE_OFF },
			.level = controls.level,
			.temperature_dc = { GRIP_TEMPERATURE_INVALID_DC, GRIP_TEMPERATURE_INVALID_DC },
		};
		uint8_t duty[2] = { 0, 0 };
		for (unsigned int i = 0; i < 2; i++) {
			if (valid[i]) {
				status.temperature_dc[i] = (int16_t)lrintf(temperature_c[i] * 10.0f);
			}
			const int16_t target_dc = grip_level_target(controls.target.command.target_dc[i], controls.level);
			if (!command_fresh) {
				status.state[i] = GRIP_STATE_COMMAND_TIMEOUT;
			} else if (target_dc == 0) {
				status.state[i] = GRIP_STATE_OFF;
			} else if (ntc_calibration[i].resistance_at_25c_ohms <= 0.0f ||
				   ntc_calibration[i].beta_kelvin <= 0.0f) {
				status.state[i] = GRIP_STATE_UNCALIBRATED;
			} else if (!valid[i]) {
				status.state[i] = GRIP_STATE_SENSOR_FAULT;
			} else if (temperature_c[i] >= GRIP_OVERTEMP_C) {
				status.state[i] = GRIP_STATE_OVERTEMP;
			} else {
				float target_c = (float)target_dc / 10.0f;
				if (temperature_c[i] < target_c - GRIP_HEATING_INTENT_MARGIN_C) {
					status.state[i] = GRIP_STATE_HEATING;
					duty[i] = grip_control_duty(temperature_c[i], target_c);
				} else {
					status.state[i] = GRIP_STATE_IDLE;
				}
			}
		}

		bool pwm_ok = true;
		if (set_heater_pwm(&pwm_left, duty[0]) != 0 ||
		    set_heater_pwm(&pwm_right, duty[1]) != 0) {
			pwm_ok = heaters_off();
			status.state[0] = GRIP_STATE_CONTROLLER_FAULT;
			status.state[1] = GRIP_STATE_CONTROLLER_FAULT;
		}

		if (can_ready) {
			(void)send_status(&status);
		}
		if (now - last_adc_log_ms >= 1000) {
			LOG_INF("NTC raw ADC left=%u right=%u divider=%u mV", raw_adc[0], raw_adc[1],
				GRIP_DIVIDER_SUPPLY_MV);
			last_adc_log_ms = now;
		}
		if (pwm_ok) {
			(void)wdt_feed(watchdog_dev, watchdog_channel);
		}
		if (duty[0] != 0 || duty[1] != 0) {
			/* Start blanking by the time the command expires, even between samples. */
			next_sample_ms = MIN(next_sample_ms, controls.target.received_at_ms + GRIP_COMMAND_TIMEOUT_MS);
		}
		while (k_uptime_get() < next_sample_ms) {
			int64_t poll_deadline_ms = MIN(next_sample_ms, k_uptime_get() + 10);
			k_sleep(K_TIMEOUT_ABS_MS(poll_deadline_ms));
			(void)update_controls(&controls);
		}
	}
}
