# Dudes Control Center

> **Disclaimer:** This software is provided "as is", without warranty of any kind, express or implied, including but not limited to the warranties of merchantability, fitness for a particular purpose and non-infringement. It accesses hardware directly: it sets fan speeds through the Embedded Controller, limits CPU frequencies and drives the keyboard controller through a kernel module. Use it at your own risk. In no event shall the authors or contributors be liable for any claim, damages or other liability, including but not limited to hardware damage, overheating or data loss, arising from or in connection with the use of this software. See sections 11 and 12 of the [GNU General Public License version 2](LICENSE) for details.

A control center for Clevo-based notebooks on Linux: fan control through the Embedded Controller (EC), CPU power modes and frequency limits, and per-key RGB keyboard lighting. Root daemons do the hardware work; a GTK3 GUI and three command-line tools talk to them. The application was initially coded with [Bionic AI Agent](https://lmstudio.ai/); code review, hardening, bug fixing and the final polish were done by [Claude](https://www.anthropic.com/claude) (Anthropic).

![Release](https://img.shields.io/github/v/release/dudewayne/Dudes-Control-Center)
![CI](https://github.com/dudewayne/Dudes-Control-Center/actions/workflows/ci.yml/badge.svg)
![Platform](https://img.shields.io/badge/platform-Linux-lightgrey.svg)
![License](https://img.shields.io/badge/license-GPL--2.0-blue.svg)

[![Keyboard Backlight tab with the zone editor](docs/screenshots/keyboard-backlight.png)](#screenshots)

> **Requirements:** a Clevo-based notebook with the Embedded Controller at I/O ports 0x62/0x66 (fan control) and an ITE 829x keyboard controller (per-key lighting); a Linux distribution on amd64 with systemd and GTK 3: a `.deb` for Debian-based ones (Ubuntu, Linux Mint, ...), an `.rpm` for Fedora and an Arch package (1.48.0). On other hardware the fan and keyboard parts may not work or may misbehave: they can be switched off in the GUI's Settings tab. See [Hardware](#hardware).

**Contents:** [Components](#components) · [Installation](#installation) · [Quick start](#quick-start) · [GUI](#gui) · [Screenshots](#screenshots) · [Command line](#command-line) · [Safety features](#safety-features) · [Configuration](#configuration) · [Building from source](#building-from-source) · [Hardware](#hardware) · [Troubleshooting](#troubleshooting) · [Credits](#credits--acknowledgments) · [License](#license)

## Components

| Component | What it does |
|---|---|
| `dcc-fan-daemon` | Fan control via EC I/O ports: fan curves (profiles), manual speed, safety overrides. systemd service with watchdog. |
| `dcc-cpu-daemon` | CPU power modes (governor + energy preference), per-core frequency profiles, a hard frequency limit. |
| `dcc-kbd-daemon` | Keyboard backlight: whole-keyboard and per-key colors, effects (Breathing, Rainbow, Wave), brightness, keyboard profiles. |
| `dcc_fan` kernel module (DKMS) | Fans and temperatures through the kernel: EC access under the ACPI EC driver's lock, the real fan duty and fan speed setting through Clevo WMI, a watchdog, a standard hwmon device (`sensors`). The fan daemon and CLI use it when it is loaded; without it they use direct port I/O only if you switch that on (Settings, with a warning). Loads only on notebooks with Clevo's WMI interface. See `man dcc_fan` and [drivers/README.md](drivers/README.md). |
| `ite_829x` kernel module (DKMS) | Driver for the ITE 829x keyboard controller: one RGB LED class device per key (`rgb:kbd_backlight*`). Written by **TUXEDO Computers** as part of [tuxedo-drivers](https://github.com/tuxedocomputers/tuxedo-drivers) (GPL-2.0-or-later), modified for this project; see [drivers/README.md](drivers/README.md). |
| `dcc-hard-limit-enforcer` | systemd timer (every 10 s) that re-applies the CPU hard limit independently of the CPU daemon. |
| `dcc-gui` | GTK3 GUI for everything above, with system tray icon. |
| `dcc-fan-cli`, `dcc-cpu-cli`, `dcc-kbd-cli` | Command-line tools for the fan, CPU and keyboard daemons. |

Commands and services use the short prefix **`dcc-`** (since 1.19.0); folders with your data, the package and the access group keep the full name `dudes-control-center`.

## Installation

Download the package for your distribution from the [latest release](https://github.com/dudewayne/Dudes-Control-Center/releases/latest) and install it with `sudo` (so the package knows your user name):

```bash
sudo dpkg -i dudes-control-center_<version>_amd64.deb                 # Debian, Ubuntu, Linux Mint
sudo dnf install ./dudes-control-center-<version>-1.fc*.x86_64.rpm     # Fedora (pulls dkms, kernel-devel, ...)
sudo pacman -U dudes-control-center-<version>-1-x86_64.pkg.tar.zst    # Arch, Manjaro, EndeavourOS
```

On Arch, `packaging/arch/PKGBUILD` builds the package from the release tarball (`makepkg -si`). The RPM and the Arch package are built and installed in Fedora and Arch containers by the CI, but have not been tested on real Fedora or Arch installations yet; the deb is the tested one. All three use the same layout (programs in `/usr/local`) and the same setup steps (`/usr/local/libexec/dudes-control-center/pkg-setup`). DKMS needs the headers of your kernel (`kernel-devel` on Fedora, `linux-headers` on Arch).

The package:
- installs the daemons, GUI, CLIs and systemd units, and starts the services
- installs the man pages (`man dudes-control-center`) and, for the GUI's Help tab, the README, changelog and license in `/usr/share/doc/dudes-control-center/`
- builds and loads the `ite_829x` keyboard module and the `dcc_fan` fan module with DKMS (signed with your MOK key if Secure Boot is set up); `dcc_fan` is also loaded at boot
- creates the group `dudes-control-center` and, at the first installation, adds your user to it (only its members and root may control the daemons)
- writes your user name to `/etc/dudes-control-center/user`, so the root daemons use your `~/.config/dudes-control-center/profiles.json` (see [Configuration](#configuration))

Uninstall with `sudo apt remove dudes-control-center`; `sudo apt purge dudes-control-center` also removes the configuration and logs. On Fedora `sudo dnf remove dudes-control-center`, on Arch `sudo pacman -R dudes-control-center` (both keep the configuration in `/etc/dudes-control-center` and the logs).

Upgrades from versions before 1.19.0 (old `dudes-control-center-*` names) are handled automatically; the old command names still link to the new ones.

## Quick start

1. Open **Dudes Control Center** from the application menu (or run `dcc-gui`); it starts in the system tray (see **Start minimized** in Settings), a left click on the tray icon shows the window.
2. **Keyboard Backlight** tab: run the **LED Wizard** once so per-key colors hit the right keys (a built-in mapping is used until then), then pick a color, build zones or choose an effect.
3. **Fan Profiles** and **CPU Profiles** tabs: choose a profile and press **Activate**; the curve and the frequencies can be edited and saved.
4. **Settings** tab: language, keyboard layout, dark/light appearance, and switches for parts that do not work on your laptop.

## GUI

```bash
dcc-gui              # starts in the tray or with the window, as set in Settings
dcc-gui --minimized  # starts in the tray
dcc-gui --show       # starts with the window open
dcc-gui --debug      # more output in GUI.log
```

| Tab | Contents |
|---|---|
| **Overview** | Live values in three columns: **Temperatures** (CPU, GPU, SSDs) and **Fan Speed** (each fan's RPM and duty, plus the manual mode switch with +/- in 10% steps from **0% (fans off)** to 100%); **GPU** (clocks, load, power state, video memory, or "sleeping": a powered-down NVIDIA, AMD or Intel GPU is not woken up) and **Power** (CPU package watts with the sustained limit, GPU watts, the laptop's draw on battery); **Battery** (charge, rate, time left, health) and **Active Profiles**. Below: per-core CPU frequencies (P/E cores marked) next to **System** (model, BIOS, processor, graphics, memory, drives, operating system, kernel). |
| **Fan Profiles** | One dropdown for all fan profiles (the one in use is marked "(Active)"): Create, Rename, Save, Delete, **Activate**, and the graphical temperature-to-fan-speed curve of the selected profile (add, edit, delete points; Save keeps them, unsaved changes are asked about before switching profiles or leaving the tab). Shows a warning with "Disable Manual Mode" while manual mode is on. |
| **CPU Profiles** | The processor (name, P- and E-cores on hybrid Intel CPUs), power mode (**Performance / Balanced / Power Save**), on laptops that offer one the **firmware power profile** a frequency profile sets (`platform_profile`, e.g. low-power / balanced / performance; on Clevo laptops without it the firmware's own modes Quiet / Power saving / Performance / Entertainment through the `dcc_fan` module; "Unchanged" by default), per-core min/max frequency profiles (Create, Rename, Save, Delete, Activate; unsaved changes are asked about before switching profiles, leaving the tab or closing), the CPU hard limit. |
| **Keyboard Backlight** | Keyboard profiles, **brightness slider**, backlight off switch, preset and custom colors, **effects** (Breathing, Rainbow, Wave), the **zone editor** (keyboard picture + zone list) for per-key lighting, the LED wizard. |
| **Settings** | Components on/off, language, appearance, start minimized, refresh interval, keyboard layout (see [Settings](#settings)). |
| **Logs** | Live GUI, CPU daemon, fan daemon and keyboard daemon logs (newest on top, errors in red). |
| **Help** | This README, the changelog and the license, formatted, with clickable links and a search field; **System Report…** shows what was detected on this computer, to copy into a GitHub issue. |
| **About** | Version, credits, links. |

**Tray icon** (a StatusNotifierItem since 1.52.0, shown on X11 and Wayland): left click shows/hides the window, right click opens a menu with CPU, fan and keyboard profiles (choosing one activates it). Closing the window minimizes to the tray; on a desktop without a tray it quits the GUI instead. Window position and size are remembered; only one GUI instance can run: starting it again opens the running one's window.

### Keyboard profiles and zones

1. Run the **LED Wizard** once: it lights each LED in turn and you click the matching key on the picture. The mapping is saved per keyboard layout in `~/.config/dudes-control-center/keyboard_led_mapping_<layout>.csv`. Keys with several LEDs (Space, Enter, ...) get all of them. "Skip" keeps an LED's current key, "No Key" marks an LED that lights no key; the label shows the key each LED has now. Until the wizard has run, a built-in mapping for this keyboard is used.
2. A keyboard profile has a **base color** (every key that is in no zone) and any number of **zones** (a name, a color and its keys). Selecting a profile in the dropdown shows it on the keyboard and the picture; leaving the Keyboard tab brings the active profile back.
3. **No zone selected**: a preset color or **Custom…** colors the whole keyboard (the base color; zones keep their colors). That is all a one-colored profile needs.
4. **Zones** (list next to the picture): **Create** a zone, then click keys on the picture to add or remove them, or drag a rectangle over neighboring keys to add or remove all of them at once (a key belongs to one zone) and pick its color with a preset or **Custom…**. **Rename** and **Delete** work on the selected zone; **Whole Keyboard** stops editing a zone. With no zone selected, clicking a key selects its zone.
5. **Effect** (next to the preset colors): **Static**, **Breathing** (the color fades in and out), **Rainbow** (all keys cycle through the colors together) or **Wave** (a rainbow runs across the keyboard; the arrow sets its direction), with a **Speed** slider. Like a color, an effect belongs to the selected zone, or to the base color when no zone is selected, so e.g. the base can run a rainbow while WASD stays red. The keyboard daemon draws the effects (up to 20 frames per second, also with the GUI closed) and pauses them while the backlight is off; the picture shows the zones' set colors.
6. **Save** (profile or zone list) stores the profile being edited; **Activate** makes it the profile in use. The keyboard daemon restores the active profile when it starts. Unsaved changes are asked about before switching profiles, leaving the tab or closing.
7. **Backlight Off** switches the keyboard off until you switch it on again, choose a color or activate a profile, also across reboots. Opening the GUI does not change the backlight.
8. **Brightness** (0-10) is the keyboard's hardware brightness and works on top of the colors. It is the same setting as the keyboard slider of the desktop (e.g. Linux Mint's battery/power applet), so either one can be used; the level is kept across reboots.

**Other keyboards** (1.44.0): the keyboard daemon also drives keyboard backlights of other laptops through the kernel's standard LED class, and the tab shows only what the keyboard can do. The status line names the kind and the driver.

| Keyboard | Found as | Keyboard Backlight tab |
|---|---|---|
| Per-key RGB (`ite_829x`) | 16 or more multicolor LEDs `rgb:kbd_backlight*` | everything above |
| One color or a few zones (e.g. `asus::kbd_backlight`, `system76_acpi::kbd_backlight`, 3-zone Clevo/TUXEDO) | 1 to 15 multicolor LEDs with `multi_intensity`; the color order comes from `multi_index` | profiles, colors, effects (no Wave), brightness, off switch; no keyboard picture, zones or LED Wizard; a color goes to all zones |
| Single color (e.g. `tpacpi::kbd_backlight`, `dell::kbd_backlight`) | a LED `*::kbd_backlight` without colors | only the off switch and the brightness; off sets the brightness to 0 and keeps the level for switching on |
| None | | a note; the daemon keeps running and looks again every 10 seconds (a driver loaded later is found) |

### Settings

Four pages, chosen in the list on the left (1.49.0); the page shown last comes back:

- **General**:
  - **Language**: system default, English (US), English (UK), German, Spanish, Japanese or Korean, after a restart of the GUI (**Restart now**). Japanese and Korean are not reviewed by a native speaker yet. The command-line tools stay in English.
  - **Mode**: follow the system, dark or light; the theme, the keyboard picture and the fan curve graph follow it.
  - **Start minimized to tray**: on (default), the GUI starts as a tray icon; off, it opens its window. The application menu entry (a per-user copy in `~/.local/share/applications`) and your startup applications that start `dcc-gui` get or lose the `--minimized` option to match. Without a system tray the GUI waits 10 seconds for one (the panel may still be starting at login), then opens its window; Settings then says that no tray was found.
  - **Refresh interval**: how often the window shows new temperatures, fan speeds, CPU frequencies, power and GPU values: every 1, 2 (default), 3, 5 or 10 seconds. The daemons control fans and CPU on their own schedule regardless.
- **Components**: switch **CPU control, fan control or the keyboard backlight** off when it does not work on your laptop or causes problems, and on again. Asks for the administrator password, applies system wide and stays after reboots and updates; the tabs and tray submenus of a switched-off part are hidden. Fan control switched off: the fans run at 100% until the next reboot, then the firmware controls them.
- **Hardware**:
  - **Charge limit** (1.46.0): stop charging at 90, 85, 80, 75, 70, 60 or 50 %, or off (100 %). Easier on a battery that is plugged in most of the time. Only where the battery driver offers `charge_control_end_threshold` (for example `thinkpad_acpi`, `asus-wmi`, `dell-laptop`, `huawei-wmi`, TUXEDO/Clevo with tuxedo-drivers); otherwise the row says so. The CPU daemon sets it and stores it system-wide (`/etc/dudes-control-center/battery-limit`), sets it again at start and checks every minute, because many firmwares forget it after a reboot or standby. A start threshold (`charge_control_start_threshold`, ThinkPads) is lowered below the limit when needed. The Overview tab's battery section shows the limit while one is set; `dcc-cpu-cli --battery-limit 80|off` sets it from a terminal.
  - **Keyboard layout**: German, English (UK), Spanish, Japanese or Korean picture and keys, preselected from the system's keyboard layout. The LED wizard mapping is kept per layout.
- **Other laptops**: only for laptops without the Clevo interface (no `dcc_fan` module): **Generic fan control** (fans with a manual mode through the kernel's standard interface; shows which driver's fans were found) and **Direct EC access** (Clevo-based laptops only), both off by default and each with a warning, the administrator password and system wide. While direct EC access is on, the page is marked with ⚠ in the list.

### CPU power modes

A power mode is a governor plus the CPU's energy performance preference (EPP), like the power profiles of GNOME/Mint/Windows:

| Mode | With `intel_pstate` (most Intel laptops) | With `schedutil` available |
|---|---|---|
| Performance | `performance` governor | `performance` governor |
| Balanced | `powersave` + EPP `balance_performance` | `schedutil` |
| Power Save | `powersave` + EPP `power` | `powersave` + EPP `power` |

Only modes the system supports are offered. Each per-core profile stores its mode (changed in the list, stored with **Save**). For the active profile a new mode takes effect right away; for another profile when it is activated. After a reboot the CPU daemon sets the active profile completely, including its power mode. `power-profiles-daemon` also sets EPP; to give this application full control: `sudo systemctl mask --now power-profiles-daemon`.

## Screenshots

Click a picture for the full size.

| Overview | Fan Profiles |
|:---:|:---:|
| [![Overview tab](docs/screenshots/overview.png)](docs/screenshots/overview.png) | [![Fan Profiles tab](docs/screenshots/fan-profiles.png)](docs/screenshots/fan-profiles.png) |
| **CPU Profiles** | **Keyboard Backlight** |
| [![CPU Profiles tab](docs/screenshots/cpu-profiles.png)](docs/screenshots/cpu-profiles.png) | [![Keyboard Backlight tab](docs/screenshots/keyboard-backlight.png)](docs/screenshots/keyboard-backlight.png) |
| **Settings** | **Logs** |
| [![Settings tab](docs/screenshots/settings.png)](docs/screenshots/settings.png) | [![Logs tab](docs/screenshots/logs.png)](docs/screenshots/logs.png) |
| **Help** | **About** |
| [![Help tab](docs/screenshots/help.png)](docs/screenshots/help.png) | [![About tab](docs/screenshots/about.png)](docs/screenshots/about.png) |

## Command line

```bash
dcc-fan-cli                  # temperatures and fan status (sudo without the dcc_fan module)
sudo dcc-fan-cli --set 40    # fan speed 0,10,...,100 (0 = fans off)
sudo dcc-fan-cli --auto      # automatic, temperature-based
dcc-fan-cli --log-level DEBUG
dcc-fan-cli --report         # system report for a bug report (no root needed)

dcc-cpu-cli                  # CPU status
dcc-cpu-cli --list-profiles
dcc-cpu-cli --apply-profile 0
dcc-cpu-cli --battery-limit 80   # stop charging at 80 % (off = 100 %), where the battery offers it
dcc-cpu-cli --hard-limit 3.8 # GHz
dcc-cpu-cli --hard-limit-get
dcc-cpu-cli --log-level DEBUG

dcc-kbd-cli                  # keyboard backlight status
dcc-kbd-cli --on | --off
dcc-kbd-cli --brightness 5   # 0 to the maximum (usually 10)
dcc-kbd-cli --color orange   # whole keyboard: R,G,B, #RRGGBB or a color name (not saved)
dcc-kbd-cli --effect wave:7:left   # static, breathing, rainbow or wave[:speed 1-10[:direction]] (not saved)
dcc-kbd-cli --list-profiles
dcc-kbd-cli --profile "Gaming"
dcc-kbd-cli --show-profile "Gaming"
```

`--help` shows all options; every program has a man page (`man dcc-kbd-cli`, ...), and `man dudes-control-center` gives an overview of all parts. `--set` and `--auto` need root; the fan status needs root only when the `dcc_fan` module is not loaded (then it uses the EC's I/O ports directly). `dcc-kbd-cli` talks to the keyboard daemon like the GUI does (members of the `dudes-control-center` group).

## Safety features

1. **Watchdog**: the fan daemon pings the systemd watchdog (`WatchdogSec=30`); if its main loop hangs, systemd restarts it. Whenever the daemon stops for any reason (crash, watchdog, stop, upgrade), `ExecStopPost=` sets the fans to 100% directly through the EC.
2. **Sensor fail-safe** (auto and manual mode): invalid readings (below 10°C, above 110°C, no answer from the EC) count as failures; after 2 in a row (~10 s) the fans are held at 100% until valid readings return. Afterwards the previous mode and speed are restored.
3. **Emergency temperature** (auto and manual mode): at 95°C or more (CPU or GPU) the fans go to 100% until the temperature drops below 90°C. In manual mode the emergency **ends manual mode**: when it clears, the fan curve (auto mode) takes over instead of going back to a low manual speed. The GUI switches to auto and says why.
4. **Safe curve fallback**: a missing or empty fan profile uses the built-in default curve, never a fixed low speed.
5. **Kernel watchdog** (with the `dcc_fan` module): the daemon writes the fan duty every 5 s; if 30 s pass without a write, the module sets the fans to 100% itself, and so does unloading it.
6. **CPU hard limit**: a maximum frequency for all cores, enforced by the CPU daemon and, independently, by a systemd timer every 10 s.
7. **Access control**: the daemons accept commands only from root and members of `dudes-control-center` (checked with `SO_PEERCRED`). Files in the user's home directory are read and written with the user's identity, never through symlinks. The Settings tab's component switches run the root helper `/usr/local/sbin/dcc-component` through polkit, which asks for the administrator password.

8. **Direct EC access only as an opt-in** (1.41.0): without the `dcc_fan` module (no Clevo WMI interface) the fan daemon writes nothing to the EC; it only monitors and the firmware controls the fans. Direct port I/O (0x62/0x66) has to be switched on in Settings → Other laptops (**Direct EC access**), after a warning that has to be confirmed, with the administrator password (`dcc-component ec-direct enable`). On laptops with another EC layout these writes can damage the hardware. Even then, the EC is first read and the ports are refused unless it answers like a Clevo EC. While in use, the Overview tab, `dcc-fan-cli` and the log say so.

9. **Generic fan control only as an opt-in** (1.43.0): on laptops without the Clevo interface whose fan driver offers a manual mode through the kernel's standard hwmon interface (`pwmN`/`pwmN_enable`, for example ThinkPad or Dell), the fan daemon can set the fan speed there. It has to be switched on in Settings → Components (**Generic fan control**), after a short warning, with the administrator password (`dcc-component hwmon-fans enable`). GPU drivers' fans are never used; the fans switch to manual mode only with the first write. Switched off, they go back to the driver's automatic mode. If the daemon stops, they run at 100% like with the Clevo interface. This works without the EC and is preferred to direct EC access.

`STATUS` of the fan daemon reports `FAILSAFE=1` while an override is active, `EC_ACCESS=module`, `hwmon`, `ports` or `none`, `EC_DIRECT=enabled` or `disabled`, `HWMON_FANS=enabled` or `disabled` with `HWMON_FANS_DRIVER=`, and while monitoring only `EC_REASON=`.

## Configuration

| What | Where |
|---|---|
| Fan, CPU and keyboard profiles, CPU hard limit | `~/.config/dudes-control-center/profiles.json` |
| Keyboard LED mapping (LED wizard), per layout | `~/.config/dudes-control-center/keyboard_led_mapping_<layout>.csv` (de, uk, es, jp, kr) |
| Keyboard layouts (key positions, pictures) | `/usr/share/dudes-control-center/layouts/<layout>/` |
| GUI settings (window position etc.) | `~/.config/dudes-control-center/config.json` |
| Whose `profiles.json` the root daemons use | `/etc/dudes-control-center/user` |
| Keyboard backlight switched off (kept across reboots) | `/var/lib/dudes-control-center/kbd_backlight_off` |

The daemons run as root, so they look up the desktop user's `profiles.json` (first match wins):
1. `DCC_PROFILES_PATH` (absolute path, e.g. in a systemd drop-in)
2. the user named in `/etc/dudes-control-center/user` (written by the package)
3. the first member of the `dudes-control-center` group
4. the user with uid 1000

Each daemon logs the chosen path once: `[CONFIG] Using ...`.

### Logs

| Log | Location |
|---|---|
| GUI | `~/.cache/dudes-control-center/logs/GUI.log` |
| Fan daemon | `/var/log/dudes-control-center/FAN_DAEMON.log` |
| CPU daemon | `/var/log/dudes-control-center/CPU_DAEMON.log` |
| Keyboard daemon | `/var/log/dudes-control-center/KBD_BACKLIGHT_DAEMON.log` |
| Hard-limit enforcer (errors only) | `/var/log/dudes-control-center/HARD_LIMIT_ENFORCER.log` |

The logs record events at the normal level (INFO): starts, connections, profile and settings changes, errors and warnings. Routine messages, such as every 5-second fan control step, the GUI's status queries and each daemon reply, are written only at DEBUG level. Each log rotates at 1 MB and keeps 5 old files. For troubleshooting, turn on the details: `dcc-fan-cli --log-level DEBUG`, `dcc-cpu-cli --log-level DEBUG` (both until the daemon restarts; `--log-level INFO` switches back) and `dcc-gui --debug`.

### Sockets and access

- `/run/dcc-fan.sock`, `/run/dcc-cpu.sock`, `/run/dcc-kbd.sock`
- Anyone may connect (mode 666), but only root and members of `dudes-control-center` may send commands; others get `ERROR Permission denied`. To add a user (takes effect immediately):
  ```bash
  sudo usermod -aG dudes-control-center <user>
  ```
- Text protocol, one command per line, several clients at once. Examples: fan daemon `STATUS`, `LIST_PROFILES`, `SET_MANUAL <pct>`, `SET_AUTO <0|1>`; CPU daemon `STATUS`, `LIST_GOVERNORS`, `APPLY_CUSTOM_PROFILE|<n>`, `GET_HARD_LIMIT`; keyboard daemon `STATUS`, `SET_KEYS_COLOR::<R,G,B>::<led,led,...|all>`, `SET_EFFECT::<effect>`, `GET_ZONES`, `LOAD_PROFILE::<name>`.

## Building from source

```bash
sudo apt install build-essential pkg-config libgtk-3-dev libdbusmenu-gtk3-dev libcjson-dev python3 gettext dkms
make -j$(nproc)          # all applications
make deb -j$(nproc)      # Debian package in build-deb/
make test -j$(nproc)     # test suite
make man-check           # man pages render without warnings (needs groff)
make deb-check           # check the built package
make stage STAGE_DIR=build-stage/root   # all files of the package in a folder (used by deb, RPM, Arch)
```

RPM (Fedora: `gcc make pkgconf-pkg-config gtk3-devel libdbusmenu-gtk3-devel cjson-devel gettext rpm-build`):

```bash
make stage STAGE_DIR="$PWD/build-stage/root"
rpmbuild -bb packaging/dudes-control-center.spec --define "_stagedir $PWD/build-stage/root" --define "pkgversion $(cat VERSION)"
```

Arch: `cd packaging/arch && makepkg -si` (builds from the release tarball of the version in the PKGBUILD).

`make test` builds the tests with AddressSanitizer and UBSan and runs them without root or hardware: the daemons run against a fake sysfs (CPU frequencies, 120 keyboard LEDs) in temporary directories, so it is safe on a machine with the daemons installed. GitHub Actions runs `make all`, `make test`, `make man-check`, `make deb` and `make deb-check` on every push and pull request, and builds the RPM in a Fedora container and the Arch package in an Arch container, installs each with its dependencies and checks it (`tests/check_pkg.sh`). Details: [tests/README.md](tests/README.md).

Source layout: the daemons and CLIs are one file each in `src/` with shared code in `dcc-common.c`, `dcc-cpu-common.c` and `dcc-kbd-common.c`; the GUI is `src/dcc-gui.c` (shared data, daemon connections, main window) with one file per tab in `src/gui/`, which `dcc-gui.c` includes (one translation unit, so the tabs share its static functions); `drivers/` holds the kernel modules, `packaging/` the deb, RPM and Arch files.

`sudo make install` installs the programs and systemd units without a package (no DKMS module, no `/etc/dudes-control-center/user`; the daemons then use the first member of the group). The `.deb` is the recommended way.

## Hardware

Designed for Clevo-based notebooks with EC access at I/O ports 0x62/0x66 and an ITE 829x keyboard controller. The fan code is based on the open-source [fan-control](https://github.com/steiiin/fan-control) project; the keyboard driver `ite_829x` comes from TUXEDO Computers' [tuxedo-drivers](https://github.com/tuxedocomputers/tuxedo-drivers).

**Tested on:** Clevo X58xWNx (X580WNT-G) with Intel Core Ultra 9, NVIDIA RTX 5090 Mobile, standard Clevo EC layout, Linux Mint.

**Sensors through the standard kernel interfaces** (also without the Clevo parts):

| What | Source |
|---|---|
| CPU temperature | `coretemp` (Intel), `k10temp` (AMD, the `Tdie` sensor where there is one) or `zenpower`; without EC access also for the fan daemon |
| NVIDIA GPU | `nvidia-smi`, only while the GPU is awake |
| Fans (generic, opt-in) | the first hwmon device with `pwmN` and `pwmN_enable` (manual mode 1, automatic 2) that is not a GPU driver; speeds from `fanN_input` |
| Firmware power profile | `/sys/firmware/acpi/platform_profile` with its `_choices`, set by a CPU profile; on Clevo laptops without it the firmware's modes through `/sys/devices/platform/dcc_fan/perf_profile` (Clevo WMI command 0x79, sub-command 0x19; 1.50.0) |
| Battery charge limit | `charge_control_end_threshold` (and `charge_control_start_threshold`) of the first battery in `/sys/class/power_supply` |
| Keyboard backlight | LED class devices in `/sys/class/leds`: multicolor `*kbd_backlight*` (`multi_intensity`, `multi_index`) or a single-color `*::kbd_backlight` (`brightness`) |
| AMD GPU | the `amdgpu` driver's sysfs values (temperature, power, clocks, load, video memory), only while the GPU is awake; the name from libdrm's `amdgpu.ids`. A discrete GPU is shown before an integrated one, an NVIDIA GPU before both |
| Intel GPU (1.47.0) | `i915` (`drm/cardN/gt_act_freq_mhz`) or `xe` (`tile0/gt0/freq0/act_freq`) for the clock (0 MHz while the GPU idles); temperature and power (from the energy counter) only on discrete Arc cards with hwmon; no load figure (Intel has none in sysfs); the name from the PCI ID list (`/usr/share/hwdata/pci.ids`). Order: NVIDIA, discrete AMD, discrete Intel, integrated AMD, integrated Intel |

AMD and Intel GPU support, generic fan control, the firmware power profile, the battery charge limit and keyboards other than the ITE 829x are built from the kernel's documented interfaces and tested with simulated sysfs trees, not yet on such hardware. Reports from such laptops are welcome: see **Reporting a problem** under [Troubleshooting](#troubleshooting).

### EC registers

| Register | Address | Description |
|---|---|---|
| CPU temp | 0x07 | CPU temperature in °C |
| GPU temp | 0xCD | GPU temperature in °C |
| Fan1 duty | 0xCE | CPU fan duty cycle (0-255) |
| Fan2 duty | 0xCF | GPU fan duty cycle (0-255) |
| Fan1 RPM | 0xD0/0xD1 | CPU fan RPM (high/low byte) |
| Fan2 RPM | 0xD2/0xD3 | GPU fan RPM (high/low byte) |

Fan percentage: the fan duty, from the EC's duty registers (`0xCE`/`0xCF`, 0-255) where the EC keeps them; ECs that take the speed through command `0x99` leave them at 0, and then the duty set by the fan daemon is shown. The RPM next to it is the measured speed (`2156220 / raw`). The percentage is not derived from the RPM, because the maximum RPM differs between fans and changes with dust and age.

### Default fan curve

Linear interpolation between the points: ≤45°C 20%, 55°C 30%, 60°C 40%, 70°C 50%, 80°C 70%, ≥85°C 100%. Custom curves are edited in the Fan Profiles tab.

## Troubleshooting

**Reporting a problem, or a laptop it was not tested on**: open the Help tab, click **System Report…**, read it, then **Copy and Open GitHub Issues** (or run `dcc-fan-cli --report`) and paste it into the [hardware report](https://github.com/dudewayne/Dudes-Control-Center/issues/new?template=hardware-report.md). It lists what was detected (model, BIOS, kernel, modules, the daemons' status, sensors, fans, keyboard LEDs, GPUs) and contains no user names, host names, serial numbers or home folder paths. **Security problems** go privately to the maintainer instead: see [SECURITY.md](SECURITY.md).

**GUI says a daemon is not running**
```bash
systemctl status dcc-fan-daemon dcc-cpu-daemon dcc-kbd-daemon
sudo systemctl restart dcc-fan-daemon
```

**`ERROR Permission denied` from a daemon**: your user is not in the control group. `id` should list `dudes-control-center`; if not, add it with the `usermod` command above.

**Profiles are not found / defaults are used**: check which file the daemons use (`grep CONFIG /var/log/dudes-control-center/*.log`) and correct `/etc/dudes-control-center/user` if needed, then restart the daemons.

**Keyboard backlight does nothing**: the Keyboard Backlight tab's status line and `dcc-kbd-cli` show which keyboard was found. On Clevo laptops check that the module is loaded (`lsmod | grep ite_829x`, `dkms status ite_829x`) and that `/sys/class/leds/rgb:kbd_backlight*` exists. With Secure Boot the module must be signed with an enrolled MOK key. Per-key colors need the LED wizard mapping. On other laptops `ls /sys/class/leds | grep kbd_backlight` shows whether the kernel driver offers a keyboard backlight at all.

**Keys light the wrong LEDs**: check the keyboard layout in the Settings tab, then run the LED wizard again for that layout.

**No tray icon (GNOME)**: since 1.52.0 the tray icon is a StatusNotifierItem (the protocol behind AppIndicator), on X11 and Wayland; on X11 desktops without one the classic tray icon is used. Plain GNOME shows it only with the [AppIndicator and KStatusNotifierItem Support](https://extensions.gnome.org/extension/615/appindicator-support/) extension (Ubuntu ships it); KDE, Cinnamon, Xfce, MATE and Budgie show it directly. Without a tray, closing the window quits the GUI and it starts with its window open; the GUI log (`~/.cache/dudes-control-center/logs/GUI.log`) has a line `System tray: ...` saying what was found.

**The desktop's keyboard brightness slider does nothing**: it talks to UPower, which has to see the current keyboard driver. The package restarts UPower after updating the driver; if the slider still does not react, run `sudo systemctl restart upower` (or log out and in).

**The desktop's keyboard slider only switches on and off** (after upgrading from a version before 1.20.0): the desktop's power daemon (e.g. Cinnamon's `csd-power`) remembers the old 0-255 range until the next login. Log out and in once.

**A low maximum frequency seems to be ignored**: a maximum (per-core profile or hard limit) is a ceiling; the CPU picks its own speed below it. Many CPUs do not go below a certain speed once they have work to do, however low the maximum is. Measured on the Core Ultra 9 275HX: about 2.2 GHz on the P-cores and 1.5 GHz on the E-cores, also at 1% load; maximums above that are kept exactly. The floor is below the kernel: measured on the X58xWNx with a 1.2 GHz maximum, the cores stayed at 2.2 GHz (P) and 1.5 GHz (E) both with `intel_pstate` active (HWP) and in passive mode (`intel_cpufreq`). The firmware also holds the CPU at a sustained 46 W (after short bursts up to 130 W) and ignores lower power limits set through the kernel (`/sys/class/powercap`). What the firmware does respect is its own power mode (1.50.0, **Firmware power profile** in the CPU profiles): under full load **Power saving** held the CPU at 28 W and 55 °C (P-cores 2.2 GHz, E-cores 1.6 GHz) and **Quiet** at 30 W, instead of 46 W and 62 °C with Performance or Entertainment. For a cool, quiet setup combine Power Save, the firmware mode Power saving and a low maximum frequency.

**The NVIDIA GPU never powers down (on-demand mode)**: Dudes Control Center does not wake it (it reads GPU values only while the GPU is awake), but every program that uses it keeps it on: the desktop itself, browsers, chat and game launchers. `cat /sys/bus/pci/devices/*/power/runtime_status` shows its state; the Overview tab says "sleeping" when it is powered down.

**"No fan control on this laptop"** (Overview tab): the `dcc_fan` module did not load (no Clevo WMI interface), and neither generic fan control nor direct EC access is in use. That is the safe default: the firmware controls the fans. If Settings shows fans with a manual mode next to **Generic fan control**, switch that on. Only on a Clevo-based laptop, switch on **Direct EC access** instead; hover over the state there to see why it was refused if the EC check fails.

**Zero or wrong temperatures, fans do not react**: your model may use a different EC layout or commands, or the BIOS may lock fan control.

**Is the `dcc_fan` module in use?** `lsmod | grep dcc_fan`, `dcc-fan-cli` (line "EC access") or `sensors dcc_fan-*`. It loads only where Clevo's WMI interface exists (`modprobe dcc_fan force=1` tries it anyway); without it the fan daemon only monitors (the firmware controls the fans) unless **Direct EC access** is switched on in Settings, which kernel lockdown (Secure Boot) does not allow anyway.

**Test the connection to a daemon:**
```bash
echo STATUS | socat - UNIX-CONNECT:/run/dcc-fan.sock
```

## Credits & Acknowledgments

Dudes Control Center was **initially coded with [Bionic AI Agent](https://lmstudio.ai/)**. **Code review, hardening, bug fixing and the final polish** were done by **[Claude](https://www.anthropic.com/claude)** (Anthropic) with Claude Code.

### Special Thanks To:
- **[LM Studio](https://lmstudio.ai/)** - For the Bionic AI Agent that initially coded this application
- **[Anthropic](https://www.anthropic.com/)** - For Claude, which reviewed, hardened, fixed and polished it
- **[steiiin](https://github.com/steiiin/fan-control)** - Creator of fan-control, the source of this project's fan control code
- **[agramian](https://github.com/agramian/clevo-fan-control)**, **[AqD](https://github.com/SkyLandTW/clevo-indicator)** and **Jonas Diemer** - Authors of clevo-fan-control, Clevo Fan Control Indicator and fanctrl.c, on which fan-control is based
- **[TUXEDO Computers](https://github.com/tuxedocomputers/tuxedo-drivers)** - Authors of the `ite_829x` keyboard backlight driver (part of tuxedo-drivers), which this project uses in modified form
- **Linus Torvalds** - Founder of Linux [Blog](https://torvalds-family.blogspot.com/)
- **The Great Linux Community** - For continuous support and innovation
- **[Clevo](https://www.clevo.com.tw/)** - For producing and selling awesome laptops

### Author
**Dudemeister**
- GitHub: [Dudes-Control-Center](https://github.com/dudewayne/Dudes-Control-Center)

## License

Dudes Control Center is licensed under the **GNU General Public License version 2** (GPL-2.0-only); the license text is in [LICENSE](LICENSE). It contains fan control code based on fan-control / clevo-fan-control (GPL-2.0) and the `ite_829x` keyboard driver by TUXEDO Computers (GPL-2.0-or-later, used under the GPL-2.0); see [COPYRIGHT.md](COPYRIGHT.md) for the origins and licenses. The package installs the details as `/usr/share/doc/dudes-control-center/copyright`.

## References

- Original fan-control: https://github.com/steiiin/fan-control
- clevo-fan-control (fan-control's origin, GPL-2.0): https://github.com/agramian/clevo-fan-control
- tuxedo-drivers (origin of the ite_829x keyboard driver): https://github.com/tuxedocomputers/tuxedo-drivers
- Tuxedo Control Center (design reference): https://github.com/tuxedocomputers/tuxedo-control-center
- GTK Documentation: https://docs.gtk.org/gtk3/
