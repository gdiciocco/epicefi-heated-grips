# Hardware reference

Open the [KiCad 9 project](heated-grips.kicad_pro) with its local symbol library, or [view the PDF](heated-grips.pdf). The editable [schematic](heated-grips.kicad_sch) passes KiCad electrical rules checking. The diagram shows the V2139 as two blocks to make the power split and logic-level changes visible. The prototype uses the common MCP2515 plus TJA1050 version with an 8 MHz crystal. For a module marked 16 MHz, build with `-- -DEXTRA_DTC_OVERLAY_FILE=/path/to/epicefi-heated-grips/overlays/mcp2515-16mhz.overlay`. Check the IC and crystal markings and trace continuity on the actual module. The V2139 marking alone does not establish a PCB revision.

## SuperMini wiring

Use the nRF52840 SuperMini in the Pro Micro form factor. Confirm the SoC pin numbers against the board's orientation and markings. The physical header numbers follow the Pro Micro numbering convention, and the pin assignments are cross-checked against the linked SuperMini schematic.

| Signal | SoC pin | Header | Connection |
| --- | --- | --- | --- |
| SPI SCK | P1.13 | 16 | V2139 SCK |
| SPI MOSI | P1.11 | 15 | V2139 SI |
| SPI MISO | P1.15 | 17 | V2139 SO |
| CAN CS | P1.00 | 9 | V2139 CS |
| CAN interrupt | P0.20 | 6 | V2139 INT, active low |
| Level button | P0.02 | 18 | Momentary switch to ground through 1 kΩ, with 100 nF at the input |
| Left NTC | P0.31 / AIN7 | 20 | Left 10 kΩ / NTC divider midpoint |
| Right NTC | P0.29 / AIN5 | 19 | Right 10 kΩ / NTC divider midpoint |
| Left PWM | P0.17 | 5 | TC4427A IN A |
| Right PWM | P0.22 | 7 | TC4427A IN B |
| Diagnostic UART TX | P0.06 | 1 | Optional 3.3 V USB–UART adapter RX, 115200 baud |
| 3.3 V logic | VCC out | 21 | V2139 MCP2515 side, both level shifters and both NTC pull-ups |
| 5 V board supply | USB-C VBUS | USB-C | DC-DC 5 V via a compliant power-only USB-C feed |
| Ground | GND | 23, 3 or 4 | Common controller ground |

Supply the SuperMini through USB-C VBUS. Leave the Li-ion battery pads and RAW open. Unplug the external USB-C power feed when flashing from a PC. Verify that the board's switched VCC output is on and measures 3.3 V after boot. [SuperMini reference and variants](https://github.com/joric/nrfmicro/wiki/Alternatives#supermini-nrf52840) · [Pro Micro header numbering](https://github.com/joric/nrfmicro/wiki/Pinout) · [Reverse-engineered SuperMini schematic](https://github.com/sasodoma/nrf52840-promicro)

Use a normally open, dry-contact handlebar button wired to P0.02 and controller ground as shown in the schematic. The firmware enables the GPIO pull-up. Keep the low-voltage button wiring separate from the heater power leads.

## Modify the V2139

1. With the module unpowered, locate the shared supply traces using continuity. On the common 18-pin MCP2515 package `VDD` is pin 18. On the SO8 TJA1050, `VCC` is pin 3. Isolate that transceiver supply from the original module VCC. Feed the original VCC pin with 3.3 V and the isolated transceiver with regulated 5 V. Leave both grounds connected. Keep or add a bypass capacitor on each respective supply.
2. Interrupt the direct **TJA1050 RXD (pin 4) → MCP2515 RXCAN (pin 2)** trace. Fit the SN74LVC1G17-Q1 buffer powered at 3.3 V with its input on RXD and output on RXCAN. The TJA1050 output can rise above the MCP2515's allowed level at 3.3 V.
3. Interrupt the direct **MCP2515 TXCAN (pin 1) → TJA1050 TXD (pin 1)** trace. Fit the SN74LVC1G07-Q1 open-drain buffer powered at 3.3 V with its input on TXCAN. Pull its output up to 5 V through 2.2 kΩ and connect it to TXD. This leaves TXD recessive if the 3.3 V side is unpowered. Add 100 nF at each buffer.
4. Verify the transceiver `S` pin is low for normal mode. Wire CANH, CANL and a common ground reference to the ECU. Fit the module's 120 Ω terminator only if this node is at a physical bus end. On a powered-off correctly terminated two-end bus expect about 60 Ω between CANH and CANL.

The linked modification shows the supply split. The schematic here additionally translates the data signals. [Supply trace reference](https://github.com/tolgakarakurt/CANBus-MCP2515-Raspi/blob/master/README.md#Wiring-Diagrams) · [MCP2515 datasheet](https://ww1.microchip.com/downloads/en/DeviceDoc/MCP2515-Family-Data-Sheet-DS20001801K.pdf) · [TJA1050 datasheet](https://www.nxp.com/docs/en/data-sheet/TJA1050.pdf) · [RX buffer](https://www.ti.com/product/SN74LVC1G17-Q1) · [TX buffer](https://www.ti.com/product/SN74LVC1G07-Q1)

## Heater and sensor circuits

- Each grip draws nominally 2.33 A at 12 V and has about 5.14 Ω of resistance. At 14.4 V a 5.14 Ω grip draws 2.8 A when the switch is on. Size connectors, wire and overcurrent protection for both heaters and check cold resistance. The schematic's 7.5 A main fuse and 1 A logic-branch fuse are prototype starting values, subject to wire ampacity and the selected converter.
- Use a switched 12 V feed, reverse-polarity and automotive surge protection, and a 5 V buck converter rated for the vehicle's supply and transients. The 5 V branch powers the SuperMini, transceiver and gate driver. Heater current comes from the protected 12 V branch through a DC-rated thermal cutoff per grip. Select and mount each cutoff to protect the actual grip surface, including under a failed-on switch.
- The TC4427A boosts both 3.3 V PWM outputs to the MOSFETs' 5 V gate drive. Each input and MOSFET gate has a pull-down. Keep driver bypass and gate resistors close to the devices. Build the heater current path with properly rated wiring, terminals and copper outside the Pro Micro headers and any solderless breadboard. [Gate driver datasheet](https://ww1.microchip.com/downloads/en/DeviceDoc/20001423J.pdf) · [MOSFET datasheet](https://www.infineon.com/assets/row/public/documents/10/49/infineon-ipd50n06s4l-08-ds-en.pdf)
- Run a separate sensor return from each electrically isolated NTC to a quiet ground at the controller. Each divider has a 10 kΩ pull-up to 3.3 V, an NTC to ground and a 100 nF filter at its ADC input. Use a common ground point for the logic and high-current returns while keeping their wiring paths separate.

## Bench checks

1. With heater power disconnected, verify 3.3 V and 5 V, ground continuity, both logic translators and the USB-only/vehicle power paths. Confirm that both gate outputs stay low at reset and in the bootloader.
2. Confirm CAN reception and the status stream. Use known resistors in place of the NTCs to exercise both inputs, including open and short. Verify the SuperMini and TunerStudio buttons share one level, that holding the physical button turns both heaters off, and that no level is restored after CAN disconnection or bus-off. Confirm that absent calibration or commands keep the outputs low.
3. With suitably rated dummy loads and an oscilloscope, verify that both gates are low before and throughout each ADC sampling window. Check the ADC node after the last PWM edge at maximum power. Adjust the settle delay only after measuring the actual response.
4. Characterize both installed NTCs and verify both targets independently with a reference thermometer on the grips. Check maximum-power, commanded-off, sensor failure and thermal cutoff behavior before installing the prototype on the motorcycle.
