<p align="right">
  <a href="README.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Assets

This directory stores reusable fonts, images, music, sound effects, and battery profiles, organized by asset type.

Keep each asset in the matching subdirectory and document its destination, naming, integration method, and source/license. Do not mix binary assets with Markdown documentation.

## Fonts

Store reusable font files and generated font sources in `fonts/`.

- Use descriptive names that include the family, weight, size, and format when relevant.
- Document the source, license, character range, conversion command, and expected destination.
- Check Flash and internal-RAM impact before adding a font; the ESP32-C3 has no PSRAM.
- Do not commit fonts whose license does not permit redistribution.

Third-party fonts in this directory:

- [Kode Mono](fonts/kode_mono/README.md) — fonts used by the FUI layout.

## Images

Store reusable source images and generated display assets in `images/`.

| File | Dimensions and format | Use and source |
| --- | --- | --- |
| [`images/home.jpg`](images/home.jpg) | 3840 × 2160, JPEG | Product hero image embedded in both project README files to foreground AI Passport and its open, maker-oriented identity. |
| [`images/readme-hardware-specs.png`](images/readme-hardware-specs.png) | 2172 × 724, PNG RGBA | Optional technical infographic retained as a reference asset; it is no longer used as the homepage hero. Generated for this repository with the built-in image generation tool on 2026-09-17; the six labels and values were checked against the documented hardware contract. |
| [`images/logo-wordmark.png`](images/logo-wordmark.png) | 1648 × 336, PNG RGBA | Transparent black wordmark extracted from the repository's original `images/logo.png`; embedded in both project README files for light backgrounds. |
| [`images/logo-wordmark-dark.png`](images/logo-wordmark-dark.png) | 1648 × 336, PNG RGBA | White version of the extracted wordmark, used by the README `<picture>` element when GitHub is in dark mode. |
| [`images/readme-ppt-controller-screens.png`](images/readme-ppt-controller-screens.png) | 1800 × 780, PNG RGB | Three v0.2.4-fui firmware working-state screens (`READY`, `LIVE` next, `LIVE` previous) composited onto the PassportSim front hardware photo `device-front.webp`, matching the simulator's hardware appearance; rendered at 1.5× with `rsvg-convert` and embedded in both root README files. The `READY` / `LIVE` screens were captured with a screenshot-only build (real UI and state machine unchanged; only SMP host authentication and HID indication I/O bypassed because the scripted BLE central cannot complete SMP bonding). No credentials or personal data; marked as a simulator preview. |
| [`images/readme-ppt-controller-hero-zh.png`](images/readme-ppt-controller-hero-zh.png) | 1800 × 630, PNG RGBA | Landscape hero embedded full-width at the top of the default Chinese root README. 1200 × 420 layout rendered at 1.5× with `rsvg-convert`, with two PassportSim hardware composites (`READY` and `LIVE`; hardware appearance from `device-front.webp`, matching the simulator) using Kode Mono and Noto Sans CJK SC; no AI image generation, and no credentials or personal data. The screens are marked as simulator previews. Editable layout source: [`images/readme-ppt-controller-hero-zh.svg`](images/readme-ppt-controller-hero-zh.svg). |
| [`images/readme-ppt-controller-hero-zh.svg`](images/readme-ppt-controller-hero-zh.svg) | 1200 × 420 viewBox, SVG | Self-contained editable Chinese hero layout source (hardware composites embedded as base64 WebP, fonts not embedded); not referenced by the README directly. |
| [`images/readme-ppt-controller-hero-en.png`](images/readme-ppt-controller-hero-en.png) | 1800 × 630, PNG RGBA | English landscape hero titled `PPT REMOTE (FUI STYLE)`, embedded full-width at the top of `README.en.md`. Same 1200 × 420 layout and PassportSim hardware composites (`READY` and `LIVE`) as the Chinese hero, using Kode Mono; no AI image generation, and no credentials or personal data. Editable layout source: [`images/readme-ppt-controller-hero-en.svg`](images/readme-ppt-controller-hero-en.svg). |
| [`images/readme-ppt-controller-hero-en.svg`](images/readme-ppt-controller-hero-en.svg) | 1200 × 420 viewBox, SVG | Self-contained editable English hero layout source (hardware composites embedded as base64 WebP, fonts not embedded); not referenced by the README directly. |

- Use descriptive names and document dimensions, pixel format, conversion steps, and destination.
- Prefer formats suitable for the 240 × 320 RGB565 display and account for Flash and internal RAM.
- Preserve editable sources where licensing permits, and record the source and license.
- Never commit device QR secrets, credentials, or personal data in images.

## Music and sound effects

Store reusable music and sound-effect sources in `music/`.

- Document the source, license, sample rate, bit depth, channels, conversion command, and destination.
- Prefer 16 kHz, 16-bit mono PCM when it matches the current BSP audio path.
- Check Flash and internal-RAM cost before embedding audio; stream or chunk long recordings.
- Do not commit media without redistribution permission.

## Battery profiles

[`battery/wanli-500mah-profile2-xil40x-20261020.txt`](battery/wanli-500mah-profile2-xil40x-20261020.txt)
contains the supplied CW2017 profile for the Wanli New Energy 500 mAh cell
(profile2, XIL40X, 2026-10-20). It is an unchanged copy of the project-supplied
file, retained at the maintainer's request for this firmware update. Its
original filename is recorded in the paired Chinese document. No separate
license was included in the supplied file.

The format is 80 lines of two hexadecimal digits, one byte per line in register
order. The BSP embeds those bytes in `components/bsp/src/bsp_battery.c`; the
host gate checks the source file and initializer for an exact match. Text-file
SHA-256: `7ea96eba4634f4495a37c25ffacd54c1deaa0693b162c892d671a2ba68460919`.
Decoded 80-byte SHA-256:
`fa7365671093ef449c5bdcfb4adb279e3d275f888109f50b6b2f21e9b96220d5`.
This is a fuel-gauge profile, not a charging configuration or a generic profile
for every 500 mAh cell; see the [hardware guide](../docs/hardware-design/AI_HARDWARE_DEVELOPMENT_GUIDE.md#9-cw2017-fuel-gauge).
