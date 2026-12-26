# pulsarctl

Native Linux control app, background battery-RGB sync daemon, and Omarchy shell bar widget for the **Hator Pulsar 3 Wireless** mouse (CompX `379a:3907` wireless receiver / `379a:3906` wired USB).

![pulsarctl screenshot](docs/screenshot.png)

## Features

- **Native Qt 6 Quick GUI (`pulsarctl`)**
  - Follows the active Omarchy theme, Hyprland corner rounding, and desktop language (`en`, `uk`, `da`) live.
  - Shows live battery percentage, charging state, battery voltage (`V`), connection mode (`2.4 GHz` / `USB cable`), and firmware version.
  - **Battery-to-RGB gradient:** smoothly maps battery level from **red (0%) → yellow (50%) → green (100%)**.
  - Full mouse RGB controls: modes (`Off`, `Wave`, `Breath`, `Solid`, `Neon`, `Dazzle`, `Laser`), color swatches, brightness (`0–9`), speed (`0–9`), and turn-off-LED-while-moving (`MovingOffLight`).
  - Hardware settings: polling rate (`125 / 250 / 500 / 1000 Hz`), debounce (`0–20 ms`), sleep timer (`30s – 10m`), active DPI stage, and Motion Sync.
- **Background sync daemon (`pulsarctl --sync-daemon`)**
  - Headless systemd user service that listens for `udevadm` hidraw hotplug events (reacts immediately on USB plug/unplug) and keeps mouse RGB synchronized with the battery level.
  - Uses a runtime lock file (`QLockFile`) so the GUI and daemon never collide on `/dev/hidraw*`.
  - Protects mouse EEPROM wear by skipping writes when color/mode/brightness/speed have not meaningfully changed.
- **Omarchy bar widget (`omarchy-plugin/rost.mouse-battery`)**
  - Compact top-bar indicator showing a mouse icon, charging bolt (`󱐋`), and percentage, with low-battery warning/urgent states and dimmed sleep state.
  - Instant plug/unplug updates via `udevadm monitor`.
  - Left-click popup with progress bar, voltage, connection mode, **Open Pulsar 3** button, and **Refresh** button.
  - Middle-click launches `pulsarctl`; right-click refreshes immediately.
- **Headless CLI**
  - `pulsarctl --status` — prints live battery/device status as JSON.
  - `pulsarctl --apply-battery-color` — writes the current battery gradient color once.

## Installation on Omarchy

### 1. Install build dependencies

```bash
omarchy-pkg-add base-devel cmake qt6-base qt6-declarative qt6-svg qt6-wayland
```

*(Already present on default Omarchy setups.)*

### 2. Clone the repository

```bash
git clone https://github.com/R0STEFAN/pulsarctl.git
cd pulsarctl
```

### 3. Add the udev rule (non-root hidraw access)

Matching vendor `379a` covers both the 2.4 GHz receiver (`379a:3907`) and wired USB mode (`379a:3906`):

```bash
sudo cp udev/70-hator-pulsar3.rules /etc/udev/rules.d/70-hator-pulsar3.rules
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=hidraw
```

### 4. Build, test, and install `pulsarctl`

```bash
bin/test
cmake --install build --prefix ~/.local
```

This installs:
- `~/.local/bin/pulsarctl`
- `~/.local/share/applications/pulsarctl.desktop` (appears in `Super + Space` as **Pulsar 3**)
- `~/.local/share/icons/hicolor/scalable/apps/pulsarctl.svg`

### 5. Enable the background battery-RGB sync service (optional)

```bash
mkdir -p ~/.config/systemd/user
cp systemd/pulsarctl.service ~/.config/systemd/user/pulsarctl.service
systemctl --user daemon-reload
systemctl --user enable --now pulsarctl.service
```

You can also toggle this service directly from the **Background sync service** switch inside `pulsarctl`.

### 6. Install the Omarchy bar widget

```bash
cp -r omarchy-plugin/rost.mouse-battery ~/.config/omarchy/plugins/
omarchy plugin validate ~/.config/omarchy/plugins/rost.mouse-battery
omarchy bar put rost.mouse-battery --section right --before omarchy.power
omarchy-restart-shell
```

*(Restarting the shell ensures the widget's `udevadm` hotplug monitor starts cleanly rather than running a cached QML component.)*

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `R` | Refresh mouse status and settings |
| `B` | Toggle battery-level RGB sync |
| `?` | Show / hide shortcuts overlay |
| `Esc` | Close shortcuts overlay |
| `Q` | Quit window |

## Hardware & Protocol Notes

All protocol details were verified directly against live **Hator Pulsar 3 Wireless** hardware (`379a:3907` / `379a:3906`, firmware `V3.13`, sensor `PAW3311`):

- **Interface:** HID Usage Page `0xFF02`, Report ID `0x08`, 17-byte reports, checksum `(0x55 - sum(bytes[0..15])) & 0xFF`.
- **Battery query (`CMD 0x04`):** `level = data[6]`, `charging = data[7] != 0`, `voltage_mv = (data[8] << 8) | data[9]`.
- **EEPROM read/write (`CMD 0x08` / `0x07`):**
  - `0`: report rate (`1000->1`, `500->2`, `250->4`, `125->8`)
  - `2`: max DPI stage, `4`: active DPI stage
  - `160..166`: RGB block `[mode, R, G, B, speed(0..9), brightness(0..9), crc]`
  - `167`: light state (`0` off, `1` on)
  - `169`: debounce (ms), `171`: motion sync, `173`: sleep timer (`value * 10` s), `179`: turn off LED while moving
- **Battery percentage jump when charging:** The mouse firmware estimates percentage from terminal battery voltage rather than a coulomb counter, so plugging in the USB cable causes an immediate voltage/percentage rise (e.g. `30% → 55%`) that settles back after unplugging.
- **USB charging LED override:** While charging over USB, the Pulsar 3 Wireless firmware hard-overrides the LED strip to built-in green breathing regardless of the color/mode stored in EEPROM. Your configured color or battery gradient takes effect immediately once unplugged.
- **Single-color HID API:** Although the strip contains multiple LEDs for built-in animations like `Wave`, the HID protocol only exposes a single shared `(R, G, B)` color and preset mode — per-LED frames cannot be streamed over USB/2.4 GHz without custom firmware.

## License

See [LICENSE](LICENSE).
