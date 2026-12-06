# epicEFI heated grips

A CAN node for two 12 V / 28 W motorcycle grips. A SuperMini nRF52840 reads one NTC per grip and drives two independent heater outputs. epicEFI sends a separate maximum temperature for each grip. The SuperMini button and the TunerStudio controls share a four-level selector, and TunerStudio displays the selected level, both measured temperatures and the controller states.

The stock build ships with both NTC calibrations unset. It reports `Uncalibrated` for a channel commanded on and keeps that heater off. Calibrate each sensor before connecting heater power. The reference circuit and ADC timing require bench verification on the assembled hardware.

- [Wiring, parts and bench checks](docs/hardware.md)
- [KiCad schematic](docs/heated-grips.kicad_sch) · [PDF](docs/heated-grips.pdf)
- [CAN protocol](docs/can.md)

## Build and flash

Use Zephyr **v4.3.0**, a Zephyr SDK with the ARM toolchain, and standard [Zephyr build prerequisites](https://docs.zephyrproject.org/4.3.0/develop/getting_started/index.html). From an activated Python virtual environment with `west` installed, run the following in a directory outside an existing west workspace.

```sh
west init -m https://github.com/zephyrproject-rtos/zephyr --mr v4.3.0 zephyr-workspace
cd zephyr-workspace
west update cmsis cmsis_6 hal_nordic
west zephyr-export
python -m pip install -r zephyr/scripts/requirements-base.txt
west build -b promicro_nrf52840/nrf52840/uf2 -d build-grips /path/to/epicefi-heated-grips
```

Disconnect the motorcycle's 5 V USB-C feed. Connect the SuperMini to a PC over USB. Pulse `RST` to `GND` twice quickly to enter the factory UF2 bootloader, then copy `build-grips/zephyr/zephyr.uf2` to the bootloader drive. Leave power to the heaters disconnected when commissioning the logic. [Zephyr board and bootloader documentation](https://docs.zephyrproject.org/4.3.0/boards/others/promicro_nrf52840/doc/index.html)

Run the host-side control and codec tests with CMake and a C compiler.

```sh
cmake -S tests -B build-host
cmake --build build-host
ctest --test-dir build-host --output-on-failure
```

## Characterize the thermistors

Do this separately for left and right with the sensor disconnected from the divider and the heater unpowered.

1. Measure resistance in ohms with a multimeter after the sensor stabilizes at two known temperatures. Use temperatures that bracket the control range, with one near 25 °C and one near 45 °C. Use a third point in between to check the fit.
2. Convert the two reference temperatures to kelvins (`T = °C + 273.15`). Calculate `Beta = ln(R1/R2) / (1/T1 - 1/T2)` and `R25 = R1 × exp[−Beta × (1/T1 − 1/298.15)]`. Enter each pair in [`include/grip_config.h`](include/grip_config.h) under the matching `GRIP_LEFT_NTC_*` or `GRIP_RIGHT_NTC_*` constants. A measured R25 at a well-controlled 25 °C can be used directly.
3. Measure the 3.3 V divider supply with the module running and set `GRIP_DIVIDER_SUPPLY_MV` to the measured millivolts. The reference uses two matched 10 kΩ, 1% pull-ups. If using a different matched value, update `GRIP_NTC_SERIES_OHMS` and verify the ADC range and settling time again.
4. Rebuild and compare both CAN temperatures against a reference thermometer across the operating range. The 3.3 V diagnostic UART logs the raw ADC readings at 115200 baud. A two-point fit needs verification on the installed NTC and grip surface, especially near the maximum setpoint and cutoff.

## Select a heating level

In TunerStudio, open **Heated Grips → Controls**. Enable the controller and set the level 4 temperature for each grip. Use **Next level** to cycle `Off → 1 → 2 → 3 → 4 → Off`, or **Off** to stop immediately from any level. Tap the momentary button on the SuperMini to advance the same selector. Hold it for about 0.65 s to switch off without passing through the higher levels. Power-up and CAN loss clear the selection.

Level 4 uses each grip's configured temperature. Levels 1–3 interpolate from 20 °C toward that temperature in steps of one quarter of the range. With a 40 °C cap, the targets are 25, 30, 35 and 40 °C. A cap of 0 disables that grip at every level.

## Control behavior

Each PWM runs at 100 Hz. Proportional regulation is capped at 68% duty before the measurement pauses, a conservative setting for 12 V heaters on a charging system near 14.4 V. Both channels briefly go inactive together for each sampling window. The firmware waits for the PWM output to stop and for the analog inputs to settle, discards the first ADC conversion for each channel, then averages three more. Each regulator computes power from its own temperature and target. `Heating` indicates a request for heat and stays asserted across measurement pauses. `Idle` means the target has been reached within the control margin. Level `0` turns both channels off.

A missing or invalid NTC reading inhibits that heater. Loss of valid CAN commands inhibits both heaters. After a CAN fault, the node requires a new valid command. The firmware watchdog and MOSFET pulldowns cover software reset. The thermal cutoff in series with each heater also covers a failed-on MOSFET.
