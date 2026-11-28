# ideashare-key-linux

[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE) ![Platform: Arch Linux](https://img.shields.io/badge/platform-Arch%20Linux-1793d1?logo=archlinux&logoColor=white) ![Wayland](https://img.shields.io/badge/Wayland-wlr--screencopy-green)

[Español](README.md) · **English**

Mirror your Linux laptop screen to a **Huawei IdeaHub** whiteboard using the **Huawei IdeaShare Key** USB dongle. Works on Arch Linux and derivatives, **including Wayland** (Hyprland, Omarchy…), where Huawei's own Linux client only sends a black screen.

> **Not affiliated with Huawei.** Huawei, IdeaShare and IdeaHub are trademarks of Huawei Technologies Co., Ltd. This repository **contains no Huawei software**: the official client is taken at build time from the virtual CD on your own key.

## TL;DR

1. Install the package once (see below).
2. Plug in the key and run `ideashare`.
3. Press the button on the key: your screen shows up on the IdeaHub. Press it again to stop.

## How it works

The key connects to the laptop over USB and to the IdeaHub over Wi‑Fi. The laptop captures the screen, encodes it as H.264 and hands it to the key over USB; the key relays it to the whiteboard. **It does not use the laptop's network.**

Huawei's client captures the screen with the legacy **X11** `XGetImage` call. On **Wayland** that fails inside XWayland (which only sees its own windows), so the client streams empty video and the whiteboard shows black.

Without modifying any Huawei file, this project adds two small pieces:

```
 your screen
     │  (1) ideashare-capture   grabs it via wlr-screencopy
     ▼
 shared memory  ── latest frame, ~30 fps
     │  (2) ideashare-preload.so   hands it to Huawei's client
     ▼
 Huawei client ──USB──▶ key ──Wi‑Fi──▶ IdeaHub
 (encodes H.264 as usual)
```

1. **`ideashare-capture`** captures the screen with `wlr-screencopy` and keeps the latest frame in shared memory, only while projecting.
2. **`ideashare-preload.so`** is loaded into Huawei's client via `LD_PRELOAD` and replaces only the screen-grab function. It also translates XWayland coordinates to Wayland ones, so the right output is projected on multi-monitor setups.

Extras: an `ideashare` CLI (open/close/toggle, status, output selection, `doctor`), an Omarchy bar widget, and a `PKGBUILD` that repackages Huawei's `.deb` with safer permissions (udev `uaccess` instead of `MODE="0666"`, no root install scripts, config kept on uninstall).

## Compatibility

| Environment | Status |
|---|---|
| **Hyprland** (Omarchy and any Arch distro) | ✅ Tested with a real IdeaHub |
| Sway, niri, river, labwc, Wayfire and other wlroots compositors | 🟡 Should work (same protocol), untested |
| **X11** sessions | 🟡 Uses Huawei's original capture, untested |
| **KDE Plasma** / **GNOME** on Wayland | ❌ No `wlr-screencopy` (see TODO) |
| aarch64 (ARM) | ❌ Not packaged yet |

Run `ideashare doctor` to check your system.

## Installation

You need an Arch-based distro, `base-devel` and the key at hand.

1. **Plug in the key.** A virtual CD with Huawei's client appears.
2. **Build and install:**

   ```bash
   git clone https://github.com/Jesus41844/ideashare-key-linux.git
   cd ideashare-key-linux
   makepkg -si
   ```

   The `PKGBUILD` looks for `com.huawei.ideasharekeyapp_7.06.1.01_x86_64.deb` on the key's CD or next to the `PKGBUILD` and verifies its sha256. Use `IDEASHARE_DEB=/path/to.deb makepkg -si` for another location.

   > **sha256 mismatch?** Your key ships a different `.deb` version than 7.06.1.01, the only one tested. Don't force it: open an [issue](https://github.com/Jesus41844/ideashare-key-linux/issues) with the file name and your `sha256sum` output.

3. *(Optional, Omarchy)* `ideashare omarchy install` adds the bar widget.
4. **Pair the key** with the IdeaHub once by plugging it into the IdeaHub itself.

## Usage

```bash
ideashare                 # open the client
ideashare toggle          # open or close
ideashare status          # key, client, projection, output and fps
ideashare outputs         # list outputs
ideashare output HDMI-A-1 # project that output
ideashare output auto     # back to the primary output
ideashare close
ideashare doctor
```

Press the key's button to start/stop projecting. To launch the client when the button is pressed: `systemctl --user enable --now com.huawei.ideasharekey.hid.service`.

Waybar (non-Omarchy): see the `custom/ideashare` snippet in the [Spanish README](README.md#waybar-otras-distros).

## Troubleshooting

- **Black screen:** update the package (`pacman -Q ideashare-key-bin`), restart the client, run `ideashare doctor`, and check `~/.log/com.huawei.ideasharekeyapp/logout/` (`Video.log` should show no new `XGetImage failed`; `MediaProServer.log` should show `sendData` > 0).
- **Key stuck in installer mode (`12d1:f000`):** unplug, wait a few seconds, replug; if it persists, attach `ideashare doctor` output to an issue.
- **USB permission errors:** the udev rule uses `uaccess`, valid only for the active local session. Log out/in (or reboot) after installing; SSH sessions won't work.
- **`doctor` says `unsupported`:** your compositor lacks `wlr-screencopy` (GNOME/KDE Wayland).

## Security notes

- `LD_PRELOAD` is applied only to the `IdeaShareKeyApp` process and replaces a single capture function.
- Huawei's client is proprietary and runs with your user's privileges; `IdeaShareKeyAppRvrsCtl` keeps `cap_dac_override` (virtual mouse/touch for reverse control, untested on Wayland and unsupported here). Install only if you trust the `.deb` on your key.

## TODO

- Capture via **xdg-desktop-portal + PipeWire** for KDE Plasma / GNOME on Wayland.
- **arm64** package and **AUR** publication.
- Untested: non-Hyprland wlroots compositors, X11 sessions, multi-monitor/scale ≠ 1 against a real IdeaHub, rotated outputs.

## Contributing

Using Sway, niri, river, labwc or X11? Open an [issue](https://github.com/Jesus41844/ideashare-key-linux/issues) with your compositor/version, IdeaHub model, `ideashare doctor` output and whether the image arrived. Pull requests welcome.

## License

Code in this repository is [MIT](LICENSE). IdeaShare's client (binaries, libraries, config, icon) is Huawei proprietary software and is not distributed here.
