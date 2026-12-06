# CAN protocol v2

Use Classical CAN at 500 kbit/s on the default Core8 CAN2 bus. Both frames use standard 11-bit identifiers, exactly eight data bytes and no RTR flag. Multibyte values are little-endian. Verify the IDs against the actual vehicle bus before attaching the node.

| ID | Direction | Timing | Payload |
| --- | --- | --- | --- |
| `0x6C0` | ECU → grips | 100 ms while enabled, plus a one-shot frame per TunerStudio button press | `02 AA LL LH RL RH TL TH` |
| `0x6C1` | Grips → ECU | 100 ms while the bus is active | `02 LS RS LV LL LH RL RH` |

`L` and `R` are left and right signed 16-bit values in tenths of a degree Celsius. In a heartbeat, `0` disables that grip and `200`–`450` set its temperature at level 4. In a one-shot action frame, both cap fields are zero and the node keeps its current caps. In status, `-32768` means the temperature is unavailable. `LV` is the current selection `0`–`4`, shared by the physical button and TunerStudio. Selection starts at `0` (Off).

| `AA` | Action | `T` |
| --- | --- | --- |
| `0` | Regular temperature-cap heartbeat | `0` |
| `1` | Advance one level, wrapping from 4 to Off | Nonzero 16-bit token |
| `2` | Turn off from any level | Nonzero 16-bit token |

The ECU increments the token for each screen action and sends each action once. The node ignores a repeated action token on the same connection. Advancing requires a fresh heartbeat. A malformed command does not renew the timeout. A transport fault or expiration of the 750 ms command lease clears the level and switches both heaters off. A heartbeat with both caps zero also clears the level. Protocol v2 requires matching firmware on both devices. A controller receiving the wrong version will leave the heaters off after its command timeout.

| State | Meaning |
| --- | --- |
| `0` | Off by selection or disabled grip |
| `1` | Enabled, idle at the setpoint |
| `2` | Heating demand active, including brief zero-PWM measurement windows |
| `3` | NTC calibration missing or invalid |
| `4` | NTC open, shorted, or measurement invalid |
| `5` | Overtemperature |
| `6` | Command timeout or no valid heartbeat received |
| `7` | Controller fault |

The ECU shows its local `8` (Offline) when the enabled bridge has no status for 1 s. A disabled bridge shows `0` (Off). TunerStudio logs unavailable temperatures as `-100 °C`. The duty cycle is internal to the controller.

For caps of 35 °C left and 40 °C right, a heartbeat is `02 00 5E 01 90 01 00 00`. Advance with `02 01 00 00 00 00 01 00`. An Off action with token 2 is `02 02 00 00 00 00 02 00`.
