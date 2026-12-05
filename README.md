# xds-t800-broker

*Also available in [中文](README.zh.md).*

Wireless broker for the XDS (Branta) T-800 bike power meter. It relays the
proprietary T-800 payload over both ANT+ and the standard Bluetooth Cycling Power
Measurement Service so that regular head units can read it.

| Device Information  | Calibration | Battery Info |
| --- | --- | --- |
| ![Device Information](assets/screenshot_dis.jpg) | ![Calibration](assets/screenshot_calibration.jpg) | ![Battery Info](assets/screenshot_battery.jpg) |

## Features

- Low power consumption suitable for touring (~5mW)
- Power, cadence and power balance readout
- Temperature either from T-800 or onboard accelerometer
- Meter battery readout (shows up as "right/1st" battery on ANT+, "external" over BLE)
- Onboard battery gauge when powered via batteries with configurable discharge curve (shows up as "left/2nd" on ANT+, "internal" over BLE)
- Offset compensation (calibration) support with offset readback (tested on a Garmin Edge 1050)
- Auto power-off feature. Press any button or use the onboard accelerometer (tilt or shake) to the wake up. Default: 10 minutes if "st,lsm6dsl-wakeup" compatible is available on I2C bus, 60 minutes if at least one button is present, else disabled.
- Bluetooth Channel Sounding
- Garmin Edge Remote emulation via ANT+ Control Profile (gated by CONFIG_ANT_CONTROL) and either onboard buttons or UGREEN LP998 Bluetooth Remote Coontrol
- LED with dimmable brightness and automatic dimming after ~1m of activity.

## Requirements

### Physical Design

![Example setups](assets/example_setups.jpg)

Left-to-right:

- Minimal: nRF52840 Dongle with an off-the-shelf unregulated
  3×AAA-to-USB adapter (battery wired directly to VBUS). 
  
  The following setup uses a clone with a built-in enclosure and weighs ~115g.
  This is best for traveling as it contains no lithium batteries and has an inconspicuous look.

- Cheapest: Nice!Nano or "Pro Micro nrf52840" clone.

  Quirk due to the Adafruit UF2 bootloader: After flashing new firmware, USB needs to be reconnected for serial to work.

  Requires an external lithium battery connected by wires (through-hole). Use `prj_18650.conf` to override the battery gauge.
  
- Smallest form factor: XIAO nRF54L15 Sense.

  You can put the board plus a small 103030 lithium battery inside the small can it came with. This setup has an additional benefit of containing an accelerometer for waking the board up frictionlessly, and taking advantage of the latest generation nRF54 series for much longer battery life.

  Requires an external lithium battery connected by wires (SMT). Use `prj_18650.conf` to override the battery gauge.

- Polished look with premade enclosure: SEEED IoT Button

  This is a battery and enclosure included solution, although it lacks ANT+ support.

  Contains a built-in Lithium battery. Use `prj_18650.conf` to override the battery gauge.

Power banks or OTG cables are not recommended: most will shut off under light load, and the battery gauge will not work.

## Power consumption

These assume typical operation conditions: 

- Pro-Micro nrf52840 is used.
- The default 50% LED brightness option is used.
- A T-800 sensor is already paired and persisted in flash.

| State | Consumption || 
| --- | --- | ---|
| Connected | ~6.4mW | ![Power when Connected](assets/power_connected.png) |
| Low power search | ~3.7mW | ![Power when Disconnected](assets/power_disconnected.png) |

### Custom battery gauge

For bespoke battery rigs, set `CONFIG_BATTERY_CELL_COUNT` and the
`CONFIG_BATTERY_GAUGE_VOLTAGE_TABLE_*` options in `local.conf` to match your
cell count and discharge curve. The defaults are tuned for three Ni-MH cells.

### Development

- Zephyr or nRF Connect SDK (NCS) v3.2.4 or higher.
- nRF52840 Dongle or any compatible nRF52 board with the necessary peripherals defined (such as 52840 DK).

For builds with ANT+ support:

- Only nRF Connect SDK is supported.
- ANT SDK module cloned under the NCS tree (`<NCS>/ant`). The SDK module must be compatible with the SDK per their release notes (exactly v3.2.4 as of 2026), otherwise you might experience radio silence!

## Configuration layers

Configuration is split into three layers so that per-deployment changes do not
touch the fixed feature list:

- `prj.conf` — Required subsystem and feature selections. You generally do not
  edit this.
- `prj_cs.conf` - Optional feature selections for Bluetooth 6 Channel Sounding on nRF54 series.
- `Kconfig.defconfig` — Factory defaults for upstream Kconfig symbols such as the
  Bluetooth device name.
- `local.conf` — Per-build local overrides. Most users can simply leave this empty.

Any file matching `*.local.conf` or `local.conf` is ignored by git, so you can
keep deployment-specific overrides out of version control.

## Building

```sh
touch local.conf # see local.conf.example for ideas

mkdir build
west build --build-dir build \
  --board nrf52840dongle/nrf52840 \
  --sysbuild -- \
  -DCONF_FILE="prj.conf" \
  -DEXTRA_CONF_FILE="local.conf" \
  -DCONFIG_ANT_EVALUATION_KEY=y \
  -DDTC_OVERLAY_FILE=boards/nrf52840dongle_nrf52840.overlay
```

`local.conf.example` shows optional overrides for
specialized setups (for example, calibrating battery gauge or changing the
Device Information Service strings). They are not recommended defaults!

## Flashing

The nRF52840 Dongle is usually programmed over USB DFU,
triggered by the side-mounted RESET button.

For encased or waterproof potted devices that do not expose the RESET button,
`src/bootloader.c` registers a `bootloader` shell command that enters the same USB DFU mode. The `selfreset` pin required for this feature is predefined for `boards/nrf52840dongle_nrf52840.overlay`.

```sh
nrfutil pkg generate \
  --hw-version 52 \
  --sd-req=0x00 \
  --application build/xds_t800_broker/zephyr/zephyr.hex \
  --application-version 1 \
  build/zephyr.zip

nrfutil device program --traits nordicDfu --firmware build/zephyr.zip
```

The "Pro Micro nrf52840" is programmed by double tapping the RST pin to ground, and then copying the UF2 file into the virtual USB drive.

The XIAO nRF54L15 is programmed via the onboard debug IC. You can either use `west flash` with a toolchain installed, or use the Factory Reset script provided by SEEED Studio [https://wiki.seeedstudio.com/xiao_nrf54l15_sense_getting_started/#restore-factory-settings].

## LED meaning

On boards with RGB leds:

- Red: broker connected to the T-800 sensor
- Green: not used, reserved for a second custom central profile
- Blue: flashes briefly for every valid power packet received

On board with only one led: blinks once every 2 seconds (twice if battery is low), additionally flashes briefly for every valid power packet received.

On boards with PWM LED support: bright during high duty scan and when connected to a peripheral, dim when low duty scanning without active central roles.

## Pairing mode

First, make sure your meter is woken up and not connected to anything else,
the green LED at the base of the crank should be flashing green.

The dongle enters pairing automatically in factory condition.
To connect the broker to a new T-800 sensor, hold the dongle button down for 3 seconds
until the blue light flashes briefly. 
This clears the stored sensor peer for this boot and lets the broker find and persist a new sensor in close proximity.

You can verify the connection via the LED on the meter turning solid green, and
the serial number showing on your head unit matching the last four digits
shown on your XDS Ride App.

Note: you need to connect to the sensor first before pairing the broker to your head unit.
ANT+ will not be activated until a sensor is connected.

## Advanced Usage and Development

### Bluetooth Privacy

Peripheral advertising privacy is off by default. In public mode the broker
advertises with its identity address and device name, which lets BLE head units
discover and pair with it.

Enabling private advertising rejects connection requests and
hides the identity address and device name from
scanners that are not currently bonded.

This is useful if you use ANT+ and use BLE only for debugging with
a bonded device that supports RPA resolution (typically phone, laptop, etc).

You can toggle private advertising at runtime with the shell command:

- `bt private` — show the current advertising mode (`Public` or `Private`).
- `bt private 1` — enable private advertising.
- `bt private 0` — return to public advertising.

The selected mode is saved to flash and restored on reboot.

### Bluetooth UART shell

The broker exposes a Zephyr shell over the Nordic UART Service (NUS) for
field tests. Because the shell includes sensitive commands like `devmem`,
the phone must form a LESC bond with the broker before NUS is usable.

For the first bond, connect the broker to a USB/UART shell and watch the
log output for the 6-digit passkey. Then pair with **nRF Toolbox** or
**nRF Connect**:

1. Scan and connect to the device named `XDS_T800_Broker` (or your
   `CONFIG_BT_DEVICE_NAME`).
2. Confirm LE Secure Connections pairing and enter the passkey shown
   in the shell log.
3. Once bonded, the UART module is unlocked and the broker streams log
   entries back to the phone.

Bonds are stored in flash and restored by `settings_load()` on boot, so the
phone only needs to pair once.

Should you decide to conduct field tests, choose a safe location and
always maintain situational awareness on the road!

### Bond management

A Zephyr shell is available over the console UART (USB CDC ACM on the dongle)
and, after bonding, over Bluetooth NUS. The following Bluetooth-related commands
are provided by `src/shell_bt.c`:

- `bt` — List Bluetooth identities, stored bonds, connections and the current
  advertising mode.
- `bt unpair` — Remove all bonds.
- `bt unpair <address>` — Remove the bond for a specific address, for example
  `bt unpair DE:AD:BE:EF:00:00`.
- `bt private [0|1]` — Get or set private advertising. Requires
  `CONFIG_BT_PRIVACY=y` (the default).

This might be helpful for removing no longer trusted devices or clearing
up bond slots for new devices.

### Central profile system

The broker is built around a `central_profile` abstraction so that the program
can be adapted to work simultaneously with even more sensors
without rewriting the Bluetooth scanning, connection, and discovery logic.

The T-800 power meter is a "dumb" peripheral that accepts connections from any
central, so the central role address is normally irrelevant. `CONFIG_BT_PRIVACY=y`
(the default) causes the broker to use randomized resolvable addresses when
acting as a central. You only need to think about this if you add a second BLE
central profile whose target device cares about or filters the central address;
disabling it requires setting `CONFIG_BT_PRIVACY=n`, which also disables private
advertising.

Third party profiles like electronic deraileurs can be defined according to `src/central_profile.h`, registered using `REGISTER_CENTRAL_PROFILE(name, &val)`, and added to the build using `-DCENTRAL_SOURCES`:

The T-800 implementation is in `src/central_t800.c`.

The main loop scans for peripherals that advertise all of the UUIDs
listed in `service_uuids` and whose device name starts with
`device_name_prefix`. When a match is found, the broker connects, discovers the
listed services, and calls `on_discovery` for each service. Once all services
are discovered, `on_connected` is called. The peer address is persisted to
settings so the broker can reconnect quickly on subsequent boots.

## License

See `LICENSE`.
