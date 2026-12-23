<p align="right">
  <strong>English</strong> · <a href="README.md">简体中文</a>
</p>

# PPT Remote (FUI Style)

<p align="center">
  <img src="assets/images/readme-ppt-controller-hero-en.png" width="100%" alt="PPT Remote (FUI Style) working interface on AI Passport: READY connected and LIVE showing">
</p>

<p align="center">
  <a href="https://github.com/AmazingAndrew/ai-passport-ppt-fui/releases/latest"><img src="https://img.shields.io/github/v/release/AmazingAndrew/ai-passport-ppt-fui?style=for-the-badge&amp;label=release&amp;color=FF6A1A" alt="Latest release"></a>
  <img src="https://img.shields.io/badge/platform-AI%20Passport-0B1016?style=for-the-badge" alt="Platform: FoloToy AI Passport">
  <img src="https://img.shields.io/badge/radio-BLE%20HID-1D4ED8?style=for-the-badge" alt="BLE HID">
  <img src="https://img.shields.io/badge/license-MIT-4B5563?style=for-the-badge" alt="MIT License">
</p>

> A dark FUI-style presentation remote for **FoloToy AI Passport**: it advertises as
> a standard Bluetooth keyboard named `PPT-Remote`, so your computer needs no
> receiver, dongle, or host app — pair it once and present.

## Interface

![AI Passport hardware with the PPT Remote working interface: READY, LIVE (next slide), LIVE (previous slide)](assets/images/readme-ppt-controller-screens.png)

*AI Passport hardware and interface preview; the hardware appearance comes from
PassportSim and matches the simulator. Left to right: `READY` (host connected),
`LIVE` (timer running, `NEXT` after `DOWN`), and `LIVE` (timer running, `PREV`
after `UP`).*

<details>
<summary>Screen regions and state chips</summary>

The 240 × 320 panel shows a dark FUI deck built around one screen:

- **Top bar** — Bluetooth glyph (dimmed until a host is connected), the
  `PPT CTRL` title, and the battery percentage with a five-segment gauge
  (hidden when no reading is available). The 2 px strip directly underneath is
  the link gauge: empty with no link, one-third blinking during pairing, and
  one-third / two-thirds / full width in red / amber / teal for
  `WEAK` / `MEDIUM` / `STRONG`.
- **Slide panel** — the running timer between the previous/next arrows, a
  one-line action readout for the last key (`STANDBY`, `PREV`, `NEXT`,
  `START SHOW`, `SEARCHING`, …), and the state chip.
- **Link panel** — one row: the host link word on the left and `SIGNAL` with
  its `STRONG` / `MEDIUM` / `WEAK` word on the right, derived from the last
  RSSI sample and throttled to one read every 1.5 s.
- **Hint bar** — a single line that always states the next useful action.

### Screen states

| State chip | Colour | Meaning |
| --- | --- | --- |
| `NO PAIR` | muted grey | Idle, not advertising; press `OK` to pair |
| `PAIRING` | orange-red | Advertising as `PPT-Remote`; the link row blinks at the 500 ms LVGL phase until a host connects |
| `READY` | teal | Host connected; arrows and `OK` are live |
| `LIVE` | green | Host connected and the slide timer is running |
| `HOLD DOWN` | amber | Reset combo armed — hold `DOWN` within 3 s to reset the bond |
| `RESET` | red | Bond records being erased; the device restarts |
| `BLE ERROR` | red | Bluetooth stack failed to initialize; only a power restart recovers it |

</details>

## Why it feels right

- **Three buttons to present** — `UP` / `DOWN` flip slides, `OK` starts the show
  and timer, and holding `OK` exits and resets the timer.
- **Status at a glance** — link gauge, slide timer, state chip, and next-step hint
  all live on one screen.
- **Automatic reconnection** — after a link drop or reboot the device
  re-advertises, so you can reconnect as soon as you are back at your computer.

## Quick start

1. **Flash the firmware** — download `FoloToy-AI-Passport-full.bin` from the
   [latest release](https://github.com/AmazingAndrew/ai-passport-ppt-fui/releases/latest)
   and follow the [official AI Passport guide](https://ai-passport.folotoy.cn/guides/)
   to connect the device and flash it.
2. **Pair** — power on and click `OK`; the screen enters `PAIRING`. Connect to
   `PPT-Remote` in your computer's Bluetooth settings; the status changes to
   `READY` once linked.
3. **Present** — click `UP` / `DOWN` to flip slides, click `OK` to start the
   slideshow and timer, and hold `OK` to exit the show and reset the timer.

## Controls

| Button | Press | Sends | Notes |
| --- | --- | --- | --- |
| `UP` | click | `Left Arrow` | Previous slide; the left arrow flashes for 800 ms |
| `DOWN` | click | `Right Arrow` | Next slide; the right arrow flashes for 800 ms |
| `OK` | click | Start-slideshow sequence | Starts the slide timer if it is not running; pressing it again leaves the timer running |
| `OK` | hold | `Escape` | Exit slideshow; stops and resets the timer |
| `UP` | hold | — | Arms the bond-reset combo for 3 s (state chip shows `HOLD DOWN`) |
| `DOWN` | hold | — | Only within an armed window: erases BLE bonding records and restarts the device |

- While no host is connected, `UP` and `DOWN` clicks do not send anything; the
  bottom hint points you at `OK` to start pairing.
- A quick double tap counts as two clicks (the button driver reports merged
  double-click events, which the firmware treats as a normal click).
- If pairing fails or is cancelled, the device drops the half-open link and goes
  back to advertising instead of waiting for a power cycle.
- After the first successful pairing the device re-advertises whenever the link
  drops (including after a reboot); to pair with a new host, hold `UP`, then hold
  `DOWN` within 3 seconds to clear the pairing and restart.

### Start-slideshow sequence

There is no way to ask a BLE keyboard host which operating system or
presentation app it runs, so `OK` click plays a three-combination sequence with
a short gap between combinations:

1. `F5` — Windows PowerPoint, WPS, LibreOffice Impress
2. `Cmd + Shift + Return` — macOS PowerPoint
3. `Cmd + Option + P` — macOS Keynote

Each host reacts to at most one of them; the others are unbound shortcuts there.
This is the same sequence the original gesture-wand remote uses. If your host
app assigns one of these combinations to something else, remap it in the app or
use the arrow keys on the device to drive the show.

## Build and test

### Prebuilt firmware

Every version tag triggers GitHub Actions to run the repository checks, build
the ESP32-C3 image, and publish the merged binary as
`FoloToy-AI-Passport-full.bin` on the
[latest release](https://github.com/AmazingAndrew/ai-passport-ppt-fui/releases/latest)
(see [`.github/workflows/build-firmware.yml`](.github/workflows/build-firmware.yml)).

For device connection and flashing instructions, follow the
[official AI Passport guide](https://ai-passport.folotoy.cn/guides/): use its
steps and official tooling with this project's `FoloToy-AI-Passport-full.bin`.

> **Note**: flashing this image replaces the stock firmware and may reset
> stored data; see
> [Firmware layout](docs/development/engineering/firmware-layout.md#flashing-and-stored-data).

<details>
<summary>Command-line flash (optional)</summary>

With a command-line tool such as `esptool`, this merged image is written at
offset `0x0`:

```bash
esptool.py --chip esp32c3 write_flash 0x0 FoloToy-AI-Passport-full.bin
```

</details>

### Build from source

Requirements are the same as the upstream baseline: ESP-IDF **v5.5.3** for
ESP32-C3. See [Environment setup](docs/development/engineering/environment-setup.md)
and [Build and test](docs/development/engineering/build-and-test.md).

```bash
./tools/validate.sh --all        # host tests, repo checks, firmware build
idf.py build                     # once ESP-IDF is active
```

`tools/validate.sh --all` produces the merged image at
`build/firmware/<hash>/FoloToy-AI-Passport-full.bin` (also exported through the
firmware debug archive) and the project build writes
`build/FoloToy-AI-Passport-full.bin`.

When flashing the resulting image, follow the
[official AI Passport guide](https://ai-passport.folotoy.cn/guides/). With a
command-line tool the image is written at offset `0x0`:

```bash
esptool.py --chip esp32c3 write_flash 0x0 build/FoloToy-AI-Passport-full.bin
```

<details>
<summary>Test details and simulator coverage</summary>

- `tests/test_ppt_timer.c` — timer arithmetic, formatting, and rollover.
- `tests/test_ui_fui_ppt_layout.c` — layout geometry, no-overlap invariants at
  240 × 320, and colour/action text mapping.
- `tests/test_app_ppt_state.c` — the whole application state machine on a fake
  clock: pairing, link transitions, arrow/OK feedback, slide timer, reset combo
  window, BLE failure latch, battery/RSSI clamping, and disconnect handling.

Static checks run through [`.github/workflows/static-checks.yml`](.github/workflows/static-checks.yml)
on pull requests and pushes to `main`; tag pushes run the firmware build and
release workflow above.

Firmware behaviour was also exercised in PassportSim (boot, `OK` pairing with a
real advertising scan for `PPT-Remote`, reset-combo arm, idle/PAIRING/HOLD DOWN
screens). The simulator's scripted BLE central does not complete SMP bonding;
the `READY` / `LIVE` working-state captures above come from a screenshot-only
build that keeps the real UI and state machine and only bypasses host
authentication and HID indication I/O. They are interface previews, not an
end-to-end host acceptance test; on-device acceptance with a real host is still
required.

</details>

## Compatibility and limitations

- `PPT-Remote` is a BLE HID keyboard. iPadOS and desktop systems accept HID
  keyboards over BLE; stock iOS and Android phones do not, so they are out of
  scope.
- Battery percentage comes from the CW2017 fuel gauge and is approximate; the
  gauge is hidden while no reading is available.
- Slide timing lives on the device only and resets every time a show is exited;
  closing the show with `OK` hold is the intended way to reset it.
- The three-button start sequence and the `SIG` quality thresholds
  (`-55` / `-75` dBm; weaker than `-75` is `WEAK`, outside `-100..-1` is `--`) are
  fixed in firmware; there is no settings menu.

## Credits

The FUI screen layout and interaction vocabulary are inspired by
[folo-ai-passport-gesture-wand](https://github.com/HwzLoveDz/folo-ai-passport-gesture-wand),
the original gesture-wand presentation remote for AI Passport. Thanks to its
author for sharing the reference design.
