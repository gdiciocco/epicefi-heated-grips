# CAN protocol v1

Use Classical CAN at 500 kbit/s on the default Core8 CAN2 bus. Both frames use standard 11-bit identifiers, exactly eight data bytes and no RTR flag. Multibyte values are little-endian. Verify the IDs against the actual vehicle bus before attaching the node.

| ID | Direction | Period | Payload |
| --- | --- | --- | --- |
| `0x6C0` | ECU → grips | 100 ms while enabled; one OFF frame on disable if CAN TX remains enabled | `01 00 LL LH RL RH 00 00` |
| `0x6C1` | Grips → ECU | 100 ms | `01 LS RS 00 LL LH RL RH` |

`L` and `R` are left and right signed 16-bit values in tenths of a degree Celsius. In the command, `0` turns a channel off and `200`–`450` request a temperature. In status, `-32768` means the temperature is unavailable. Byte 0 is the protocol version and reserved bytes must be zero. A malformed command does not renew the timeout. The node shuts both outputs off when the last valid command is 750 ms old.

| State | Meaning |
| --- | --- |
| `0` | Off by command |
| `1` | Enabled, idle at the setpoint |
| `2` | Heating demand active, including brief zero-PWM measurement windows |
| `3` | NTC calibration missing or invalid |
| `4` | NTC open, shorted, or measurement invalid |
| `5` | Overtemperature |
| `6` | Command timeout or no valid command received |
| `7` | Controller fault |

The ECU shows its local `8` (Offline) when the enabled bridge has no status for 1 s. A disabled bridge shows `0` (Off). TunerStudio logs unavailable temperatures as `-100 °C`. The duty cycle is internal to the controller.

Example command for 35 °C left and 40 °C right is `01 00 5E 01 90 01 00 00`. Turning both sides off sends `01 00 00 00 00 00 00 00`.
