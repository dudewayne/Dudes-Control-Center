# Changelog - Dudes Control Center

All notable changes to this project are documented in this file. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning](https://semver.org/): a **Feature** raises the minor version (1.31.0 → 1.32.0), a **Fix** the patch version (1.32.0 → 1.32.1). Feature versions, and fixes that matter for every installation, are published as [GitHub releases](https://github.com/dudewayne/Dudes-Control-Center/releases) with the tested `.deb`. Versions with a git tag (all from 1.15.0 on, some earlier ones) link to the changes since the previous tag.

Programs and services were named `dudes-control-center-*` before 1.19.0 (for example `dudes-control-center-fan-daemon`, now `dcc-fan-daemon`); older entries use the old names.

## [Unreleased]

## [1.52.7] - 2026-12-19

### Fixed

**Fan control**
- **A hanging `nvidia-smi` no longer stops the fan control.** The fan daemon waited for it without a time limit, so a stuck NVIDIA driver kept it from the temperature checks until systemd restarted it. It now runs beside the fan control and is ended after 5 seconds; meanwhile the GPU temperature comes from the notebook's own sensor.
- **The `dcc_fan` watchdog keeps trying.** When no program controls the fans any more and setting them to 100% fails, the kernel module tries again every 5 seconds. It used to try once.
- **The fan daemon starts after a crash even if another program has its old process number.** It took that program for a second fan daemon and refused to start.

**CPU**
- **Frequencies set by command stay.** `SET_MAX_FREQ`, `SET_MIN_FREQ` and governor policies with frequencies answered OK and were undone within 6 seconds. They now stay until a profile is applied; the hard limit remains the maximum.
- **No more rewriting every 5 seconds on CPUs with two kinds of cores.** If the hard limit is above what a core can do, the daemon wrote and logged the limit again and again.
- **The first CPU profile you create is no longer active without being applied**, and a new power mode does not take over the energy preference of a deleted one.
- **`dcc-cpu-cli` reports errors.** `--apply-profile`, `--governor` and `--hard-limit` returned success even when the daemon refused; `--apply-profile abc` applied profile 0. `dcc-cpu-cli` and `dcc-fan-cli` also no longer wait forever for a daemon that does not answer, and the example in the help (`--governor perf`) is now a governor that works.
- **The battery charge limit can be stored on every installation**, also if `/etc/dudes-control-center` did not exist when the CPU daemon started.
- **The hard limit check that runs beside the daemon finds the right user** when `/etc/dudes-control-center/user` names one that no longer exists. It did nothing then, without a message.

**Keyboard**
- **No flood of log messages when the keyboard backlight disappears during an effect** (driver unloaded, controller reset). The daemon reports it once, stops the effect, and shows the active profile again when the backlight is back.
- **A new keyboard profile is empty.** It could start with the base color and effect of a profile deleted before.
- **Profile names are checked.** Names longer than 63 bytes were cut, and each save added another profile with the same name; empty names were accepted.
- **Missing or wrong values in keyboard daemon commands are errors.** A missing one was replaced by the value before it, and text counted as 0, so `SET_COLOR abc` switched the keys off.

**Security and installation**
- **Rejected connections no longer fill the log.** Any user could write as many lines as they wanted into the logs; now there are at most 5 a minute, then only their number.
- **The way to `profiles.json` is checked and opened in one step.** A symbolic link exchanged between the check and the opening could have led the root daemons to another user's file.
- **An update does not add anyone to the `dudes-control-center` group again.** Whoever installed it was added each time, also after having been removed from the group. Only the first installation does that now.
- The GUI saves its window position through a temporary file, so `config.json` is never left half written.
- The fan module uses the new name of a kernel function that newer kernels will remove. The automatic builds on GitHub have read-only rights and use fixed versions of their building blocks.

With this, all findings of the code and security review of 1.52.2 are fixed. One is only explained: the Arch `PKGBUILD` cannot contain the checksum of the source archive it is part of.

## [1.52.6] - 2026-12-19

### Fixed
- **Tray menu: the right CPU profile name.** Choosing the second CPU profile in the tray menu showed the name of the first one in the status bar and the log, the third that of the second. The right profile was activated.
- **No more error windows while the fan daemon is stopped.** The GUI opened "Daemon is not running!" again after every OK, also while it was hidden in the tray. It now appears only when the GUI starts with its window open; after that the **Fan Profiles** tab shows that the daemon is not connected, and the GUI connects by itself as soon as it is back. If the fan daemon was not running when the GUI started, its profiles are loaded then.
- **Late answers are not mixed up.** When the CPU or keyboard daemon did not answer within 3 seconds, its late answer was taken for the answer to the next command. As for the fan daemon since 1.50.1, the GUI now drops old data and connects again.
- **No connections left open.** Each restart of the fan daemon left one closed connection open in the GUI.
- **The GUI no longer crashes when the keyboard daemon closes the connection right away** (found while fixing the above). It connected again and again from within itself until it crashed. The daemon does this for a user who is not in the `dudes-control-center` group.

These are findings 3.4 to 3.7 of the code and security review of 1.52.2. The GUI now talks to all three daemons through the same code. Also from that review: the tray menu no longer loses a few bytes of memory each time it is rebuilt.

## [1.52.5] - 2026-12-19

### Fixed
- **The active CPU profile is applied completely after a start.** After a reboot the CPU daemon set only the profile's frequencies and firmware mode, not its governor and energy preference (EPP): with an active "Performance" profile the CPU could run in power saving mode while the GUI showed the profile as active. Governor and EPP are now set at start too, and checked once more after 10 seconds, because `power-profiles-daemon` sets them at boot as well; the CPU daemon now starts after it. A power mode you choose in those 10 seconds is kept. Without an active profile nothing is changed, as before. This is finding 2.5 of the code and security review of 1.52.2.

## [1.52.4] - 2026-12-19

### Fixed
- **The keyboard daemon no longer writes foreign memory into the key mapping file.** When it converted an old LED wizard mapping (`keyboard_led_mapping.csv` from before 1.18.7) to the new LED numbering, a file with many entries and a very long last line made it read past the end of its buffer and write that memory of the root daemon into the user's file. Only a specially made file does this, not one from the LED wizard, and nothing in the daemon was overwritten. The buffer is now always large enough, and the file stays unchanged if something does not fit. This is finding 2.4 of the code and security review of 1.52.2; the other places in the daemons that build texts this way were checked and are safe.

## [1.52.3] - 2026-12-19

### Fixed
- **Many fan commands at once no longer stop the temperature checks.** Every fan write takes half a second, and the fan daemon worked through everything one client had sent before it did anything else: 78 `SET_MANUAL` commands in one packet kept it from the temperature checks, the 95 °C emergency override and the systemd watchdog for 39 seconds, after which systemd restarted it. Each client now gets a short turn, and its remaining commands are carried out in order between the temperature checks and the other clients. The GUI waits for every answer and never sent such bursts.
- **A missing or invalid number no longer switches the fans off.** The fan daemon read text as 0, so `SET_MANUAL abc`, or `SET_MANUAL` without a number, answered OK and stopped the fans (only the emergency override at 95 °C was left). `dcc-fan-cli --set abc` did the same. All numbers in fan daemon commands are now checked completely, and wrong ones are refused with an error and without any change; `SET_AUTO` takes only 0 or 1.
- **A damaged fan curve in `profiles.json` is not used in part any more.** When the saved curve had an invalid point (edited by hand, or a damaged file), the fan daemon lost the hottest point instead: 60% at 92 °C where the curve said 100%. Temperatures and speeds out of range were taken as they were. Such a profile now gets the built-in safe curve, which the GUI then shows, and the daemon logs a warning with the profile's name. The daemon does not change the file; the next save in the GUI stores the built-in curve.

These are findings of the code and security review of 1.52.2.

## [1.52.2] - 2026-12-10

### Fixed
- **Left click on the tray icon shows and hides the window again.** Since 1.52.0 a left click opened the menu like a right click: libayatana-appindicator, used for the tray icon since then, gives the panel no left-click action (no `Activate` method). The GUI now provides the StatusNotifierItem itself, on D-Bus: a left click shows or hides the window as before 1.52.0, a right click opens the menu (exported with libdbusmenu-gtk3), on X11 and Wayland. On X11 desktops without a StatusNotifierItem host the classic X11 tray icon is used, as before 1.52.0. The dependency changes from libayatana-appindicator to libdbusmenu-gtk3 (deb `libdbusmenu-gtk3-4`, RPM and Arch `libdbusmenu-gtk3`), which also ends the deprecation warnings of 1.52.1 on Fedora.
- **The window comes to the front.** Opened from the tray icon (click or **Show Application**), the window could stay behind the window you had worked in last: the click reaches the GUI over D-Bus without an input event of its own, and window managers keep focus with the newer input. The window is now raised with the X server's current time on X11, and with the activation token the panel sends with the click on Wayland (`ProvideXdgActivationToken`). A left click on a window that is open but covered by other windows brings it to the front instead of hiding it.

## [1.52.1] - 2026-12-05

### Fixed
- **RPM build with newer libayatana-appindicator.** Version 0.5.94 and newer (Fedora) mark the library's GTK functions deprecated in favour of its GTK-free successor, and the RPM build, which treats warnings as errors, stopped at the tray code of 1.52.0. The library works as before; the warning is now switched off for the tray code only. No change for the deb or the Arch package.

## [1.52.0] - 2026-12-05

### Added
- **Tray icon on Wayland.** The tray icon was a classic X11 tray icon (`GtkStatusIcon`), which no Wayland desktop shows: there the GUI ran without a visible icon, and with *Start minimized* (the default) it could not be reached at all. It is now a StatusNotifierItem (AppIndicator, through `libayatana-appindicator3`), shown on X11 and Wayland by KDE, Cinnamon, Xfce, MATE, Budgie and GNOME with the AppIndicator extension; on X11 desktops without one the library falls back to the classic tray icon. The menu is unchanged. A StatusNotifierItem gets no left-click event of its own: a click opens the menu (**Show Application** first), a middle click shows the window. New dependency: `libayatana-appindicator3-1` (deb), `libayatana-appindicator-gtk3` (RPM), `libayatana-appindicator` (Arch).
- **Desktops without a tray.** The GUI checks for a tray when the window is closed, when it starts minimized and when Settings opens, and logs what it found (`System tray: ...` in `~/.cache/dudes-control-center/logs/GUI.log`). Without a tray, closing the window quits the GUI instead of hiding it, a minimized start waits 10 seconds for a tray (the panel may still be starting at login) and then opens the window, and Settings shows a note under *Start minimized to tray*.

## [1.51.3] - 2026-12-05

### Fixed
- **Newer GitHub Actions in the CI.** `actions/checkout` 5 → 7 and `actions/upload-artifact` 6 → 7, as proposed by Dependabot ([#1](https://github.com/dudewayne/Dudes-Control-Center/pull/1), [#2](https://github.com/dudewayne/Dudes-Control-Center/pull/2)); the CI passed with both on those pull requests. Only the build on GitHub changes, not the programs.

## [1.51.2] - 2026-12-05

### Fixed
- **Security policy.** A new `SECURITY.md` asks people to report security problems privately through GitHub's private vulnerability reporting (now switched on for the repository) instead of in a public issue, and says what counts: root access or other users' files through the daemons, the polkit helper or the package scripts, memory safety bugs in the daemons or kernel modules, and anything that makes the fan control unsafe. Only the latest release gets security fixes. The README points to it under *Reporting a problem*.
- **Dependabot for the GitHub Actions.** `.github/dependabot.yml` proposes a pull request each week when a new version of `actions/checkout` or `actions/upload-artifact` comes out. The C code has no package manager for Dependabot to watch.

## [1.51.1] - 2026-12-05

### Fixed
- **CPU temperature in the Overview from the CPU's own sensor.** With EC access (the `dcc_fan` module or direct EC access), the Overview showed the Embedded Controller's CPU value (EC register 0x07), which reads a few degrees below the CPU's package sensor: 65 °C against 68 °C under load on an X58xWNx, 42 against 48 °C at idle, so other tools such as Cinnamon's sensors applet showed more. *CPU* now shows the package sensor (coretemp *Package id 0*, k10temp/zenpower on AMD), and a second line *Fan sensor (EC)* shows the EC's value, which the fan curve and the firmware use (explained in its tooltip). The fan control itself is unchanged. The fan daemon's `STATUS` has a new `CPU_PKG_TEMP` line for this; without a package sensor, or with an older daemon, the Overview shows the EC's value as before.

## [1.51.0] - 2026-12-01

### Added
- **Shown when running in a virtual machine.** In a VM there are no fans, no keyboard controller and usually no cpufreq driver or temperature sensor, and the programs reported each missing part as a problem. They now detect the VM (the `hypervisor` CPU flag and the DMI names: VirtualBox, VMware, QEMU/KVM, Hyper-V, Xen, Parallels and others) and say so instead:
  - **Daemon logs:** one INFO line per daemon naming the VM, e.g. `Running in a virtual machine (VirtualBox): no CPU frequency control (no cpufreq driver); power modes and frequency limits have no effect`. They replace the CPU daemon's warning per governor read and error per core at startup, and the fan and keyboard daemons' missing-hardware warnings.
  - **GUI Overview:** a line above the sections names the VM and why fans, keyboard and CPU frequencies show no values, the System section has a *Virtual machine* row, and the fan section says there are no fans to control.
  - **System report** (`dcc-fan-cli --report`, GUI): a `Virtual machine:` line (`no` on real hardware).

  Only messages change: nothing is switched off in a VM. Found by a test install in VirtualBox.

### Changed
- **CPU temperature warning only once.** Without a CPU sensor the CPU daemon logged `Could not read CPU temperature` every time the GUI asked, every 2 seconds (about 43,000 lines a day). It is now logged once, and again only after the sensor could be read in between.
- **Temperatures without a sensor show `--`** in the Overview instead of `-1°C`.

## [1.50.5] - 2026-12-01

### Fixed
- **Version in the daemon logs.** The fan, CPU and keyboard daemons logged their start and stop without a version number (only the GUI had one), so a log could not tell which version wrote it. The Makefile now passes the version to the daemons as well, and `FAN_DAEMON.log`, `CPU_DAEMON.log` and `KBD_BACKLIGHT_DAEMON.log` show it in their start and stop lines, e.g. `Daemon starting (version 1.50.5)...`.

## [1.50.4] - 2026-12-01

### Fixed
- **Hard-limit enforcer failing after a fresh install.** Until the GUI had run once, `~/.config/dudes-control-center` did not exist, and `dcc-hard-limit-enforce` stopped with an error every 10 seconds: "Failed to start dcc-hard-limit-enforcer.service" six times a minute in the journal and a growing `HARD_LIMIT_ENFORCER.log`. A missing folder, or a folder without `profiles.json`, now means there is no hard limit to enforce yet (the CPU daemon applies its built-in one), and the script ends quietly. A symlinked or root-owned folder, a file that exists but cannot be read and a missing or invalid `cpu_hard_limit_hz` are still errors. Found by a test install in a VM.

## [1.50.3] - 2026-11-29

### Fixed
- **Menus and drop-down lists after a display scale change.** After unplugging an external 1080p screen, the laptop's 4K screen switches to 2× scale (Cinnamon first sends a doubled font size, then the right one after a restart). Drop-down lists and the tray menu then opened in a frame of the wrong size, cut off or with empty space, even after restarting Cinnamon: GTK 3 keeps the size hidden popups had when they were last shown. When the scale, the font DPI or the monitors change, the GUI now resets its hidden popup windows, rebuilds the lists of all drop-downs and the tray menu.

## [1.50.2] - 2026-11-29

The remaining (low-severity) findings of the code and security review of 1.50.0.

### Security
- **Sandboxed services.** All root services now run with systemd sandboxing: no new privileges, a private `/tmp`, `/usr`, `/boot` and `/etc` read-only (except the CPU daemon's stored charge limit), no kernel module loading, kernel log or clock access, Unix and netlink sockets only, restricted namespaces, native system calls only, and no writable-and-executable memory where possible. Not used: `ProtectHome` (the daemons write your profiles) and `ProtectKernelTunables` (they write to `/sys`).
- **Services moved to `/usr/local/lib/systemd/system`.** The units were installed in `/etc/systemd/system`, which belongs to the administrator (and overrides package units). The update replaces the links that enabled the old files.
- **Symlinks on the path to profiles.json.** The daemons only checked the last part of the path. A symlink further up (e.g. `~/.config`) pointing into another user's home made root act on that user's file with that user's identity. Such a symlink must now be root's or belong to the owner of the folder (dotfile setups keep working).
- **dcc_fan: fewer WMI calls for everyone.** Every read of `pwm1`/`pwm2` (readable by all users) ran a Clevo WMI method; the value is now kept for a second. `wmi_faninfo` and `ec_values` (three WMI calls or six EC reads per read) are readable by root only.
- **Socket clients are checked against their own group list first** (from the kernel) before the user database, whose lookups can be slow with LDAP/SSSD and ran inside the fan control loop.

### Fixed
- **profiles.json: two saves at the same moment could lose an update.** The GUI, the CPU daemon and the keyboard daemon each read, change and replace the file. They now take a lock (`profiles.json.lock`) for that; the GUI asks the daemons first and holds the lock only while reading and writing the file. After 2 seconds a save goes ahead anyway, so nothing can block the daemons.
- **Refused CPU settings reported as set.** Writes to the CPU's sysfs files did not check the kernel's answer (it arrives when the file is closed), so a governor, preference or frequency the driver refused still gave "OK". The error is now reported and logged.
- **Hard limit range.** `SET_HARD_LIMIT` accepted any non-zero value (1 Hz pinned the CPU at its lowest speed through the enforcer). It now has to lie between the cores' lowest frequency and 20 GHz (above the cores' maximum means no limit), also when read from profiles.json. When the daemon refuses a value, the GUI shows the limit in force again, so the refused value is not saved; the enforcer never applies a limit below the cores' minimum.
- **Fan profiles:** an empty name or one that already exists is refused when a profile is created, like when it is renamed (a second "Default" could never be deleted).
- **Purging the package** removed `~/.config/dudes-control-center` in every home folder; it now removes only that of the desktop user the daemons served.
- The keyboard daemon's output is no longer thrown away (start-up problems show in the journal).
- Small fixes: status messages leaked their text, an unchecked memory allocation in the keyboard daemon, an unknown auto-switch condition is refused.

### Removed
- `start-daemon.sh` and `restart-daemon.sh`: outdated developer scripts (they killed the daemon and copied a unit into `/etc/systemd/system`).

## [1.50.1] - 2026-11-29

Fixes from the code and security review of 1.50.0.

### Security
- **CPU daemon: stack buffer overflow from a long frequency.** `parse_frequency()` copied the digits of a frequency into a 32-byte buffer without a length check. A member of the control group could crash the root daemon with a long number in `SET_MIN_FREQ`, `SET_MAX_FREQ` or `CREATE_GOVERNOR` (the stack protector of the Ubuntu build turned it into a crash and restart). Frequencies are now parsed with a length limit; anything that is not a number with an optional `Hz`/`kHz`/`MHz`/`GHz` unit (spaces allowed) is refused.
- **RPM and Arch builds hardened.** The Makefile ignored `CFLAGS` and `LDFLAGS` from the environment, so makepkg's flags were dropped and the RPM was built without the usual hardening (Fedora's compiler enables little of it by itself). They are now used; the CI's RPM job passes FORTIFY, stack protector, stack-clash protection, CET, PIE and full RELRO. The deb already had these through Ubuntu's compiler defaults.

### Fixed
- **Fan curves with more than about 39 points lost their hottest points.** The fan daemon cut every command at 256 bytes, stored what arrived of a longer curve and answered OK; the GUI said "Curve saved" and saved the shortened curve. Commands may now be 1024 bytes (50 points fit), and a curve is only stored when all points are complete and in range (0–120 °C, 0–100 %). Otherwise it is refused with an error, the old curve stays, and the GUI keeps your edits on screen. `ADD_CURVE_POINT` checks the range too.
- **Deleting a CPU profile could make another profile active.** Deleting a profile listed before the active one shifted the active index to the next profile, whose frequency limits the daemon then applied every 5 seconds; deleting the active profile made the next one active. The active profile now stays the same; after deleting it, no custom profile is active (the hard limit still applies). The GUI saved the profile shown for editing as the active one; it now saves the profile the daemon runs.
- **dcc_fan: possible kernel crash when the module was unloaded.** The watchdog was cancelled before the device was removed, so a fan speed write in between (the fan daemon writes every 5 seconds) armed it again, and it ran after the module was gone. The device is now removed first. A package update now stops the fan daemon before it reloads the module.
- **ite_829x keyboard driver:** the color/brightness callback sleeps (USB request) and is now registered as the sleeping variant (an LED trigger could call the other one where sleeping is not allowed); a failed memory allocation is handled; the error paths at probe no longer stop a device that was never started; errors registering the key LEDs are handled; a pending Fn-key action is cancelled before the driver goes away.
- **GUI ↔ fan daemon:** replies are read until an end marker (the fan daemon now ends each reply with a NUL byte, like the CPU and keyboard daemons) with a timeout. A single blocking read froze the GUI while the fan daemon hung, and a reply that arrived in pieces was taken as the answer to the next command.
- Saving profiles leaked a little memory in the CPU and keyboard daemons each time (the replaced JSON section was not freed).

## [1.50.0] - 2026-11-29

### Added
- **Clevo firmware power modes in the CPU profiles.** On Clevo laptops without the ACPI `platform_profile` (such as the X58xWNx), the **Firmware power profile** of a frequency profile now offers the firmware's own modes: **Quiet**, **Power saving**, **Performance** and **Entertainment**, set through Clevo's WMI interface (command 0x79, sub-command 0x19) by the `dcc_fan` module, as Clevo's own software does. Unlike frequency limits, the firmware respects them: measured on the X58xWNx under full load, Power saving held the CPU at **28 W and 55 °C** and Quiet at 30 W, instead of 46 W and 62 °C with Performance or Entertainment.
- `dcc_fan` module: `/sys/devices/platform/dcc_fan/perf_profile` (write a mode; reading shows the last one written, since the firmware cannot be asked).
- The CPU daemon writes the Clevo mode on every apply, and sets the active profile's mode again at its start and after resume from standby (the firmware may fall back to its default). STATUS reports `PLATFORM_PROFILE_SOURCE=acpi|clevo`.
- Standby is noticed from the difference between the boot clock (which counts the sleep) and the monotonic clock; half a second of difference is enough, so short standbys count too.
- Readable, translated names for the firmware power profiles in the CPU profile editor and the Overview tab (Low power, Balanced, Power saving, ...).
- Overview tab, Active Profiles: the firmware mode has a row of its own (**Firmware mode**), shown on laptops that offer one; appended to the power mode it was cut off ("Performance (performance) (firmware: Ent…").
- Tests: Clevo modes without the ACPI interface (choices, saved and set, refused names, written on every apply), the labels in the GUI, the Firmware mode row.

### Fixed
- After a keyboard daemon restart (e.g. during a package update) the GUI asked for a keyboard profile with an empty name and logged an error for it; an empty name is no longer asked for.

### Changed
- README troubleshooting *A low maximum frequency seems to be ignored*: the measured floor (2.2 GHz P-cores, 1.5 GHz E-cores, also in passive mode) and the firmware power modes as what actually lowers power and heat.

## [1.49.2] - 2026-11-29

### Fixed
- **All messages in the status bar at the bottom of the window.** The CPU Profiles and Keyboard Backlight tabs showed theirs in a line of their own inside a section (on the CPU tab also for Hard Limit Apply, under the profile section), the other tabs in the status bar. Now every message goes to the status bar; the empty message lines are gone, which also removes the extra free space below the Create ... Activate buttons on the CPU and Keyboard tabs.
- The status bar showed a return symbol after some messages and the daemon's raw replies ("OK Profile created: 456 (index 3)"). Messages are now one clean line; the Fan Profiles tab's actions show readable, translated texts ("Profile '456' created", "Curve saved", "Fan speed set to 40%"), and a failed action shows "Error: ..." with the reason.
- Tests: messages in the status bar (line breaks, OK/ERROR replies, success and error of an action), no message line of its own on the CPU tab.

## [1.49.1] - 2026-11-29

### Changed
- The **Status** tab is now called **Overview**: it shows far more than status values (GPU, power, battery, active profiles, per-core frequencies, system information). Renamed everywhere: the tab label and the texts that mention it, the translations (Übersicht, Resumen, 概要, 개요), the source file (`src/gui/gui-overview.c`) and its functions, the screenshot (`docs/screenshots/overview.png`), README, man pages and the issue template. Other meanings of "status" (the daemons' `STATUS` command, the status bar, the daemon status lines on the other tabs) stay. Older entries below keep the old name.

## [1.49.0] - 2026-11-28

### Changed
- **Settings tab with four pages**, chosen in a list on the left instead of one long column:
  - **General**: language, dark/light mode, start minimized, refresh interval;
  - **Components**: CPU control, fan control, keyboard backlight;
  - **Hardware**: battery charge limit, keyboard layout;
  - **Other laptops**: generic fan control and direct EC access, with a note that they are only for laptops without the Clevo interface, so nobody switches them on while looking for something else. While direct EC access is on, the page is marked with ⚠ in the list.
- The Settings tab shows the page that was open last (`settings_page` in `config.json`). Each page scrolls on its own.
- "Generic fan control (other laptops)" is now just "Generic fan control", since it is on the Other laptops page.
- Tests: every Settings row on its page, the remembered page, the warning mark.

## [1.48.2] - 2026-11-28

### Fixed
- Fan Profiles: changing a curve point's **temperature** in the edit dialog had no effect; only the fan speed was taken over. Both are now applied, and the point moves to its place in the list and the graph. A value typed into the dialog without pressing Enter is taken over as well.
- Test: editing a curve point (temperature, re-sorting, fan speed only, a new point).

## [1.48.1] - 2026-11-27

### Changed
- The GUI's source is split up: `src/dcc-gui.c` (12,400 lines) keeps the shared parts (data, daemon connections, main window, `main`) and includes one file per tab from `src/gui/` (Status, Fan, CPU, Keyboard, Logs, Help/About, Settings, tray, appearance, keyboard layouts). It is still one translation unit, so the code itself is unchanged: preprocessed, the old and the new source contain the same definitions; only one prototype was added. Nothing changes for users; the translations are the same, only their order in the template follows the files.

## [1.48.0] - 2026-11-27

### Added
- **RPM package** for Fedora (`packaging/dudes-control-center.spec`) and **Arch package** (`packaging/arch/PKGBUILD` with its install file), next to the deb in the releases. Same layout as the deb (programs in `/usr/local`), with dependencies (dkms, gtk3, cjson, librsvg, polkit) and the same setup at install and removal. They are built and installed in Fedora and Arch containers by the CI, but not yet tested on real Fedora or Arch installations.
- `make stage STAGE_DIR=<folder>`: all files of the package in a folder; the deb, the RPM and the Arch package are built from it.
- `tests/check_pkg.sh`: checks an installed RPM or Arch package (programs start and find their libraries, group, units, DKMS source, permissions).

### Changed
- The install steps (control group and user, DKMS modules, services) moved from the deb's postinst and prerm into `/usr/local/libexec/dudes-control-center/pkg-setup`, which the deb, RPM and Arch install scripts call. It skips the services where systemd is not running (containers, chroots), and without sudo it takes the only user with a home folder as the desktop user. A service that fails to start no longer aborts the installation.
- `make clean` also removes `build-stage`.

## [1.47.0] - 2026-11-27

### Added
- **Intel GPUs**: the Status tab, the fan daemon's STATUS and `dcc-fan-cli` show an Intel GPU with the `i915` or `xe` driver: the name from the PCI ID list (`/usr/share/hwdata/pci.ids`, e.g. "Intel Alder Lake-P GT2 [Iris Xe Graphics]"), the clock (`gt_act_freq_mhz` or `tile0/gt0/freq0/act_freq`; 0 MHz while the GPU idles), and on discrete Arc cards with hwmon the temperature and the power from the energy counter. Intel offers no load figure in sysfs, so none is shown. Like the other GPUs it is read only while awake.
- GPU order: NVIDIA, discrete AMD, discrete Intel, integrated AMD, integrated Intel.
- Tests: integrated (i915) and discrete (xe) Intel GPUs, the order against AMD, names, power from the energy counter, a sleeping and an unknown Intel GPU, and the Status tab's lines for an Intel GPU.

### Changed
- `dcc-fan-cli` shows only the GPU values the GPU offers (it used to print nothing without a power reading).
- "No NVIDIA or AMD GPU" is now "No NVIDIA, AMD or Intel GPU".

## [1.46.0] - 2026-11-27

### Added
- **Battery charge limit**: Settings → **Battery** → **Charge limit** stops charging at 90, 85, 80, 75, 70, 60 or 50 %, or is off (100 %); easier on a battery that is plugged in most of the time. Only where the battery driver offers `charge_control_end_threshold` (e.g. `thinkpad_acpi`, `asus-wmi`, `dell-laptop`, tuxedo-drivers); otherwise the row is inactive and says why. The CPU daemon sets it (`SET_BATTERY_LIMIT|<50-100>`), stores it system-wide in `/etc/dudes-control-center/battery-limit`, sets it again at start and checks it every minute, because many firmwares reset it after a reboot or standby. A start threshold (`charge_control_start_threshold`) at or above the new limit is lowered to 10 below it. STATUS reports `BATTERY_LIMIT=`, `BATTERY_LIMIT_SAVED=` and `BATTERY_LIMIT_DEVICE=`.
- The Status tab's battery section shows "Charge limit: 80 %" while a limit is set; `dcc-cpu-cli` shows it and sets it with `--battery-limit <50-100|off>`; the system report shows the thresholds' values.
- Tests: the charge limit in the CPU daemon (stored limit at start, start threshold, refused values, a firmware reset, off, a battery without a limit) and the Settings row (inactive, not offered, a value set elsewhere, refused by the daemon).

### Changed
- The Settings tab scrolls when the window is too small for its sections.

## [1.45.0] - 2026-11-27

### Added
- **System report** for bug reports from laptops Dudes Control Center was not tested on: **System Report…** in the Help tab opens it in a window to read first, with **Copy** and **Copy and Open GitHub Issues**; `dcc-fan-cli --report` prints it (no root needed). It lists the model and BIOS, distribution, kernel, CPU, loaded kernel modules, the switched-off components and opt-ins, the three daemons' STATUS (per-core lines summed up), hwmon devices with their sensors, fans and pwm modes, thermal zones, keyboard LEDs, the firmware power profile, graphics cards and power supplies.
- **Privacy**: the report contains no user names, host names, serial numbers or home folder paths. DMI serial numbers and UUIDs are never read; the user name (also the desktop user the daemons serve and sudo's user), the home folder and the host name are replaced by `<user>`, `<home>` and `<host>`.
- A GitHub issue template **Hardware report** that asks for the report.
- Tests: the report against a fake `/sys`, `/proc` and `/etc` with fake daemons (contents, a daemon that is not running, no serial number, user name, home folder or host name), and the Help tab's report window.

## [1.44.1] - 2026-11-27

### Fixed
- A daemon restart (for example during a package update) no longer leaves `[ERROR]` lines in the GUI log: a daemon that closed the connection is logged as "… daemon closed the connection (restarted or stopped) - reconnecting" at INFO, and the follow-up "Received error response" line is gone. Other socket errors are still errors.
- The GUI log shows the reconnect after a daemon restart: "Connected to … successfully!" was dropped as a repeat when the GUI had logged it less than a minute before (for example right after it started). Connection messages are no longer filtered as repeats.
- The three daemons' connection lines are the same now: "Fan daemon connected" (likewise CPU, Keyboard), after a lost connection "… daemon connected again". They replace "Connected to daemon successfully!", "Connected to CPU daemon successfully!", "Connected to keyboard daemon successfully!", the extra "Reconnected to the CPU daemon" and "Keyboard daemon connection lost - reconnecting".

### Changed
- The Logs tab shows `[ERROR]` lines in red.
- Activating a keyboard profile that does not exist (e.g. a typo in `dcc-kbd-cli --profile`) discarded the colors in use: the keys kept their colors until the next change, then switching the light off and on started from an empty profile. The profile is now looked up first; an unknown name changes nothing and is logged once.
- Keyboards without per-key LEDs (one color or a few zones) no longer offer the **Wave** effect and its direction, which only makes sense across a key matrix; a profile with Wave shows Rainbow there.

## [1.44.0] - 2026-11-27

### Added
- **Keyboards of other laptops** through the kernel's standard LED class. The keyboard daemon tells three kinds apart and STATUS reports them as `KBD_TYPE=per-key|rgb|white|none` with `KBD_DRIVER=`:
  - **per-key RGB** (`ite_829x`, 16 or more multicolor LEDs): unchanged;
  - **one color or a few zones** (1 to 15 multicolor LEDs, e.g. `asus::kbd_backlight`, `system76_acpi::kbd_backlight`, 3-zone keyboards): profiles, colors, effects, brightness and the off switch; the color order is read from `multi_index`;
  - **single color** (`*::kbd_backlight` without colors, e.g. `thinkpad_acpi`, `dell-laptop`): on/off and brightness; off sets the brightness to 0 and keeps the level for switching on, also across restarts; switching it off or on with the Fn key is noticed.
- The Keyboard Backlight tab shows the kind and driver and only the parts the keyboard can use: no keyboard picture, zones or LED Wizard without per-key LEDs; only the off switch and brightness for a single-color keyboard. The tray menu has no keyboard profiles for a single-color keyboard.
- `dcc-kbd-cli` shows the kind of keyboard and refuses `--color`, `--effect` and `--profile` on a single-color keyboard.
- Tests: one-color, zone, single-color and missing keyboards in the keyboard daemon and CLI (channel order, on/off, kept level, Fn key, a backlight that appears later), and the Keyboard tab for each kind.

### Changed
- Without any keyboard backlight the keyboard daemon keeps running and looks again every 10 seconds instead of exiting; systemd used to restart it every 3 seconds, which filled the log on laptops without one.
- The keyboard daemon's log names the kind of keyboard and the driver in one line instead of one line per LED (those are at DEBUG level now).
- Colors are written in the channel order of `multi_index`; a driver that rejects values above its `max_brightness` gets them scaled.

## [1.43.0] - 2026-11-27

### Added
- **Generic fan control** for laptops without the Clevo interface: when the fan driver offers a manual mode through the kernel's standard hwmon interface (`pwmN` and `pwmN_enable`, for example `thinkpad_acpi` or `dell_smm_hwmon`), the fan daemon can drive those fans with the fan profiles and all safety checks. **Opt-in**: Settings → Components → **Generic fan control**, after a short warning, with the administrator password (`dcc-component hwmon-fans enable|disable`, file `/etc/dudes-control-center/hwmon-fans`). The Settings row shows which driver's fans were found. GPU drivers' fans are never used; the fans switch to manual mode only with the first write. Switched off, they go back to the driver's automatic mode (`dcc-fan-cli --release-hwmon`). It is preferred to direct EC access when both are allowed.
- The Fan Speed section, `dcc-fan-cli` and the log name the driver while generic fan control is in use; STATUS reports `EC_ACCESS=hwmon`, `HWMON_FANS=` and `HWMON_FANS_DRIVER=`.
- **Firmware power profile in CPU profiles**: on laptops that offer `/sys/firmware/acpi/platform_profile` (e.g. low-power / balanced / performance), a frequency profile can set one when it is applied; **Firmware power profile** in the CPU Profiles tab, "Unchanged" by default, saved with the profile (`platform_profile` in `profiles.json`, daemon command `SET_CUSTOM_PROFILE_PLATFORM`). The Status tab shows the current one next to the power mode; the CPU daemon's STATUS reports `PLATFORM_PROFILE=` and `PLATFORM_PROFILE_CHOICES=`. Hidden on laptops without it.
- Tests: generic fans (opt-in, GPU fan skipped, manual mode only on the first write, speeds, keepalive, release), the Settings row and its warning, the firmware power profile in the CPU daemon (refused choice, stored, applied, unchanged), the CPU daemon's temperature from `k10temp`.

### Changed
- The CPU daemon's tests use a fake hwmon tree, so they no longer read the real `/sys/class/hwmon`.
- The reason shown without fan control names generic fan control as well.

## [1.42.0] - 2026-11-27

### Added
- **AMD GPUs**: the Status tab, the fan daemon's STATUS and `dcc-fan-cli` show an AMD GPU's temperature, power, clock, memory clock, load and video memory from the `amdgpu` driver's sysfs values, with the marketing name from libdrm's `amdgpu.ids`. Like the NVIDIA GPU, it is only read while it is awake; a powered-down GPU shows "sleeping". A discrete AMD GPU is shown before an integrated one, an NVIDIA GPU before both. Integrated GPUs have no memory clock: the Status tab then shows the clock alone.
- **AMD CPU temperature everywhere**: the CPU daemon reads the CPU temperature from `coretemp`, `k10temp` or `zenpower` first (AMD laptops often have no CPU thermal zone); `k10temp` uses the `Tdie` sensor where there is one instead of `Tctl`, which can carry an offset.
- README: a table of the sensors read through standard kernel interfaces.
- Tests: AMD discrete and integrated GPUs (asleep, awake, without the `amdgpu` driver, name lookup), a sleeping GPU's hwmon not being read, `k10temp` Tdie/Tctl and `zenpower`, the Status tab's GPU lines.

### Changed
- The GPU temperature scan over `/sys/class/hwmon` skips GPUs that are runtime-suspended, because older `amdgpu` kernels wake a GPU for a hwmon read.
- The CPU daemon no longer falls back to `hwmon0`'s first sensor for the CPU temperature (on many laptops that is a charger or a battery).
- Without a supported GPU the Status tab says "No NVIDIA or AMD GPU".

## [1.41.0] - 2026-11-27

### Added
- **Direct EC access is an opt-in with a warning.** Without the `dcc_fan` module (no Clevo WMI interface) the fan daemon used to fall back to direct port I/O on 0x62/0x66 on its own; on a laptop with another EC layout those writes can change charging, power or thermal settings or overheat the hardware. Now it is off by default: the fan daemon only monitors (CPU temperature from coretemp/k10temp), the firmware controls the fans and nothing is written to the EC, also not the 100% fail-safe. Settings → Components has a **Direct EC access (unsupported hardware)** switch: switching it on shows a warning that has to be confirmed ("I understand the risk..."), asks for the administrator password and restarts the fan daemon. The state shows whether it is not needed (module in use), in use, refused or off.
- **EC check before any port write**: with the opt-in, the daemon and `dcc-fan-cli` first read the EC and refuse the ports unless it answers like a Clevo EC (CPU temperature register steady over three reads and within 20 °C of the CPU's own sensor, fan speed registers 0 or 200-10000 RPM). The reason is logged and shown in the GUI.
- If the `dcc_fan` module is removed while the fan daemon runs and direct EC access is not available, the daemon switches to monitoring only and logs it once; the shutdown fail-safe then writes nothing instead of logging a failed write. Without EC access `dcc-fan-cli` shows the fan speeds as unknown (`--`) instead of 0 RPM, and the 100% command run when the fan daemon stops logs a single line when it is refused.
- The warning before switching on direct EC access opens as a normal dialog with a title, centered on the window, and does not block the GUI while it waits.
- `dcc-component ec-direct enable|disable` (file `/etc/dudes-control-center/ec-direct-access`), shown by `dcc-component status`.
- The Fan Speed section says when there is no fan control ("the firmware controls the fans", reason as tooltip) or when direct EC access is in use. `dcc-fan-cli` names the EC access and the reason; `--set`/`--auto` explain why they cannot work. Fan daemon `STATUS`: `EC_ACCESS=none`, `EC_DIRECT=`, `EC_REASON=`.
- Tests: the module removed while the daemon runs (monitoring only, no fail-safe write), no opt-in → no port access and no writes, the opt-in file, port I/O refused without root, the plausibility rules, CPU temperature from coretemp, monitor-only daemon (no writes for sensor failure or emergency, `SET_MANUAL` refused), the GUI's Fan Speed states.

### Changed
- **Upgrade note**: on laptops without the `dcc_fan` module that relied on the automatic port I/O fallback, the fans are now left to the firmware until **Direct EC access** is switched on in Settings. Clevo laptops with the module (the usual case) are not affected.

## [1.40.1] - 2026-11-26

### Changed
- **Settings tab tidied up**: three sections instead of six. **Components** now holds its note about the administrator password (it was at the bottom of the page); **Language & Display** has language, keyboard layout and dark/light mode; **Behavior** has start minimized to tray and the refresh interval. Labels and controls are aligned in a grid, and each explanation is a smaller grey line under its control. Shorter notes for start minimized and the refresh interval; the option `--minimized` is shown in a monospace font, so its two hyphens no longer run together.

## [1.40.0] - 2026-11-26

### Added
- **Settings: refresh interval** for the live values in the window (temperatures, fan speeds, CPU frequencies, CPU and GPU power, GPU clocks): every 1, 2, 3, 5 or 10 seconds, stored as `refresh_interval` in `config.json` and applied right away. It used to be fixed: 2 seconds for the Status and Fan Profiles tabs, 5 seconds for the CPU values. Default 2 seconds for all. The daemons keep controlling fans and CPU on their own schedule.
- **Settings: start minimized to tray** (on by default, as before) or with the window open. Switching it adds or removes `--minimized` in the Exec line of the application menu entry (a per-user copy in `~/.local/share/applications`, removed again when it is not needed) and of the user's startup applications that start `dcc-gui` (only the Exec line changes; symlinks are not followed).
- `dcc-gui --minimized` and `--show` override the setting; **Restart now** (language) keeps `--debug` and opens the window again.
- **Starting the GUI again opens the running one's window** (it used to exit without doing anything), also with `--minimized` (the menu entry has it while Start minimized is on): the option only decides how a fresh start begins. The running GUI listens on `$XDG_RUNTIME_DIR/dcc-gui.sock` (mode 0600). A second start exits with status 0 instead of 1.
- Tests: the refresh interval is stored and read back, values not offered fall back to 2 seconds, both timers are replaced on a change, the keyboard sync stays about every 6 seconds; the start setting, the Exec rewriting (other options and programs, other groups, symlinks, the user's own menu copy) and the second-start request.

### Changed
- CPU frequencies and CPU power now refresh at the same interval as the rest of the Status tab (were every 5 seconds).
- The fan daemon caches the NVIDIA values for 0.9 seconds instead of 3, so a 1-second interval shows fresh GPU values; `nvidia-smi` still runs only while the GPU is awake.

## [1.39.0] - 2026-11-26

### Added
- **Status tab: System section** with what does not change: model and mainboard, BIOS version and date, processor (with P- and E-cores), graphics (the NVIDIA name from its driver, which does not wake a sleeping GPU; other GPUs from the PCI name list), memory ("64 GB (62.5 GB usable)"), the drives with model and size ("SSD 1: Samsung SSD 990 PRO 4TB, 4 TB"), operating system and kernel. All readable without root; the serial number and RAM type/speed (root only) and the host name (it would show in screenshots) are left out.
- Tests: the System section from fake firmware, memory, drive, OS and PCI data (placeholder vendor names, drive order and sizes, graphics names, loop devices and non-graphics devices left out); NVMe temperatures numbered like the drives.

### Changed
- **New Status layout**: three columns of two sections each (Temperatures and Fan Speed | GPU and Power | Battery and Active Profiles), then Per-Core CPU Frequencies next to System. Manual fan control is one row in the Fan Speed section (switch, -, speed, +; the note is its tooltip) instead of a section of its own.
- **Names only once**: the processor and GPU names are in the System section; the per-core frequencies and the GPU section show only live values. NVMe temperatures are "SSD 1", "SSD 2", ... in the order of the drive list, not the long model names.

## [1.38.1] - 2026-11-26

### Fixed
- **Unsaved-changes question only every other click**: after *Cancel* in the question that comes up when leaving the CPU, Fan Profiles or Keyboard tab with unsaved changes, clicking the same tab again did nothing; only a click on a different tab asked again. GTK had already moved its focus to the clicked tab before the switch was cancelled, so it took the next click on that tab as a click on the current one. The focus now goes back to the tab that stays shown.
- Tests: two real mouse clicks on a tab whose switch is cancelled must ask twice.

## [1.38.0] - 2026-11-25

### Added
- **Processor name**: the CPU tab's *CPU Information* starts with *Processor*, e.g. "Intel Core Ultra 9 275HX (8 P-cores, 16 E-cores)" (name from `/proc/cpuinfo` without "(R)", "(TM)" and Intel's "CPU @ x GHz"; P- and E-cores on hybrid Intel CPUs, physical cores counted once with Hyper-Threading). The Status tab shows the same line at the top of the per-core frequencies.
- **P/E core labels** on hybrid CPUs: "Core 0 (P)", "Core 8 (E)" in the Status tab's per-core frequencies and the CPU tab's profile grid; useful with the different speed floors of P- and E-cores.
- Tests: name cleanup (Intel, older Intel with "@ GHz", AMD), CPU lists, P/E counting with Hyper-Threading, non-hybrid CPUs.

### Fixed
- **The GUI would not start again after Exit** when it had been started from the desktop's menu: the quit process stayed a zombie (Cinnamon did not collect it), and the single-instance check took the zombie's PID for a running GUI ("Another instance already running"). Zombies and PIDs of other programs no longer count; killing did not help because a zombie is already gone.
- Tests: zombie, running `dcc-gui`, other program and no process.

### Tests
- The keyboard effect tests wait for a complete frame: on a slow CI runner they caught a frame halfway (the daemon writes it key by key) and failed. CI uploads the test folders of a failed run as one archive (the fake sysfs names with ':' were rejected).

### Documentation
- README: the Help tab screenshot renewed (shows the `dcc_fan` module and the effects in the components list).
- README: the Status and CPU Profiles screenshots renewed (processor name, P/E core labels).

## [1.37.0] - 2026-11-25

### Added
- **Status tab: Power, GPU and Battery.** New layout: Temperatures | Fan Speed | Power in the first row, Manual Fan Control | GPU | Battery in the second, per-core frequencies and active profiles below.
  - **Power**: CPU package watts with the sustained limit (the CPU daemon measures the kernel's RAPL energy counter, which only root can read; on the X58xWNx the firmware's 46 W), GPU watts, and the whole laptop's draw while it runs on the battery.
  - **GPU** (NVIDIA): name, graphics and memory clock, load with the power state (P0-P8), video memory used/total; "Sleeping (powered down)" when the driver has switched it off.
  - **Battery**: charge, charging/discharging with the rate in watts and the time to full or empty, health (full charge in % of the design capacity, cycle count when the battery reports one).
  - **Temperatures** also lists the NVMe drives by model name.
- `STATUS` of the CPU daemon has `CPU_POWER_W` and `CPU_POWER_LIMIT_W`, the fan daemon's `GPU_STATE` and `GPU_*` values; `dcc-cpu-cli` shows the package power, `dcc-fan-cli` the GPU.
- Tests: GPU values with a fake PCI tree and a fake `nvidia-smi` (not run while the GPU sleeps, one cached call while awake, `[N/A]` fields), CPU power from a fake RAPL counter (including the wrap-around and the limit), battery (charge- and energy-based), NVMe and GPU parsing in the GUI.

### Fixed
- **The NVIDIA GPU could never power down**: the fan daemon ran `nvidia-smi` for the GPU temperature on every 5-second control step and every Status request, which wakes a GPU in on-demand mode. It now checks the GPU's PCI power state first and asks only while the GPU is awake (at most every 3 s, all values in one call); while it sleeps, the EC's GPU sensor gives the temperature. Other programs that use the GPU still keep it on (see README, Troubleshooting).
- **Decimals lost with a decimal-comma locale**: the GUI read numbers from the daemons with `atof()`, which follows the locale; with e.g. German or Austrian number format "4.7" became 4 (CPU load in the CPU tab, now also the power values). Numbers from the daemons and data files are read locale-independently.

### Documentation
- README screenshots of the Status (new Power, GPU and Battery sections), Logs and About tabs renewed; the home folder path in the Logs screenshot is blurred.

## [1.36.1] - 2026-11-25

### Fixed
- Logs tab: the keyboard daemon's log tab is called **Keyboard Backlight Daemon Log**, like *CPU Daemon Log* and *Fan Daemon Log* (it was *Keyboard Backlight Log*); translated in all UI languages.

### Documentation
- README: all screenshot titles in the table are centered (only the first row was).

## [1.36.0] - 2026-11-25

### Added
- **`dcc_fan` kernel module** (DKMS, built and signed together with `ite_829x`, loaded at boot through `/usr/lib/modules-load.d/dudes-control-center.conf`). It gives the fan daemon and `dcc-fan-cli` access to fans and temperatures through the kernel instead of writing to the EC's I/O ports 0x62/0x66 from user space:
  - the EC is read through the kernel's ACPI EC driver, under the lock the firmware's own EC accesses use, so the two can no longer interleave;
  - no `ioperm` is needed, which kernel lockdown (usually on with Secure Boot) forbids;
  - the fan duty shown is the one the firmware reports through Clevo's WMI interface (this EC's duty registers 0xCE/0xCF always read 0, so the Status tab used to show the duty the daemon had set);
  - the fan speed is set through Clevo WMI (`SET_FANSPEED_VALUE`), or EC command 0x99 under the EC lock with `method=ec`;
  - a standard hwmon device `dcc_fan` (`temp1/2_input`, `fan1/2_input`, `pwm1/2`), so `sensors` and desktop monitors show CPU and GPU temperature and both fans;
  - a watchdog: the fans go to 100% when no fan update comes for 30 s (the daemon writes every 5 s), and when the module is unloaded.
  It loads only where Clevo's WMI interface exists (`force=1` to try anyway). Without it, the daemon and CLI work as before with port I/O; they switch back by themselves if the module is unloaded and find it again after a reload. Measured on the X58xWNx: WMI and EC give the same results, the firmware takes every duty as given (no rounding of low values), and at very low duties the fans stop: the GPU fan at 8% (it turns at 12%), the CPU fan at 4% (it turns at 8%).
- `dcc-fan-cli` without options works without root when the module is loaded, and shows the EC access method; the fan daemon logs it at start and reports `EC_ACCESS=module|ports` in `STATUS`.
- Man page `dcc_fan(4)`; the fan daemon, CLI and overview pages mention the module.
- Tests: the hwmon backend against a fake hwmon tree (detection, reading, writing, keepalive, reload, removal); `make deb-check` checks the DKMS source, the boot loading, the maintainer scripts and the copyright entry.

## [1.35.0] - 2026-11-24

### Added
- **Keyboard effects: Breathing, Rainbow and Wave.** The Keyboard tab has an **Effect** dropdown, a **Speed** slider (1-10) and, for Wave, a **direction** (→ ← ↓ ↑) between the preset colors and *Whole Keyboard*. Like a color, an effect belongs to the selected zone, or to the base color when no zone is selected: the base can run a rainbow while a WASD zone stays red or breathes. Breathing fades the region's color in and out; Rainbow cycles all its keys through the colors together; Wave runs a rainbow across the keyboard (it uses the controller's 6 × 20 key matrix, so it needs no layout). Effects are previewed live, stored with the profile (`"effect": "wave:5:right"` in `profiles.json`) and drawn by the keyboard daemon, also when the GUI is closed; they pause while the backlight or its brightness is off.
- **`dcc-kbd-cli --effect <effect>`**: an effect for the whole keyboard, not saved (`static`, `breathing[:speed]`, `rainbow[:speed]`, `wave[:speed[:right|left|down|up]]`); the status shows whether an effect is running.
- Daemon protocol: `PREVIEW` takes `r,g,b@effect` for the base color and zones, `GET_ZONES` / `GET_PROFILE` report ` effect=…`, new `SET_EFFECT::<effect>`, `STATUS` has `EFFECTS=0|1`.
- Tests: effects drawn on the fake LEDs (Rainbow changes over time, Wave per column, Breathing only in its zone, nothing while switched off), saved and loaded with a profile, invalid effects rejected, the CLI option; the GUI's effect parsing, encoding and unsaved-change detection.

### Changed
- **Faster keyboard updates (`ite_829x`)**: every color write sent the unchanged keyboard brightness as a second USB message. The driver now sends it only when it changes, which doubles the rate: all 120 keys 19.5 frames per second (before 9.7), a 20-key zone 116 (before 58), measured on the X58xWNx. The daemon writes only keys whose color changed.

### Fixed
- `dcc-fan-cli` without root printed "port 0x62X" in its error message; the stray "X" is gone.

### Documentation
- README screenshots of all tabs renewed (effect controls, new logo, Help tab in the tab bar), and a screenshot of the Help tab added.
- README: the fan status (`dcc-fan-cli` without options) needs root like `--set` and `--auto`; CI also runs `make man-check` and `make deb-check`; effects in the components table, the quick start and the keyboard daemon's commands (`SET_EFFECT`); `make man-check` in the build steps; the package's man pages and Help tab files in the install list.

## [1.34.4] - 2026-11-24

### Changed
- **New About logos for dark and light mode**: the About tab shows `logo_dark.png` or `logo_light.png` to match the window's appearance and swaps them when the appearance or the desktop theme changes. Their solid backgrounds (near-black and white) were made transparent with soft edges, so the logo sits directly on the window in any theme's gray. They replace the single `logo.png`; an older `logo.png` and the application icon remain fallbacks.
- **Application icon from the new logo** (menu, window, tray): cut from the new dark-mode logo with a transparent background, installed in 256, 128, 64 and 48 px (`/usr/share/icons/hicolor`) so menus and panels get sharp small versions.

### Fixed
- The window icon is taken from the icon theme; it was loaded from a relative path (`DudesControlCenter.png`) that only existed when the GUI was started in the source folder.

- Tests: both logos load with transparent corners, and switching to light mode replaces the logo; `make deb-check` checks that both logos and the four icon sizes are installed.

## [1.34.3] - 2026-11-24

### Changed
- **Quieter logs**: routine messages are written only at DEBUG level, so the logs keep days of real events instead of a few hours. Measured before: the fan daemon wrote a line every 5 s (about 2.3 MB a day), the CPU daemon logged the GUI's STATUS request every 5 s (about 1.5 MB a day), and the GUI log filled its 1 MB in about 4 hours with the window open (per-core values, curve points, refresh timer, every daemon reply). The volume was never a risk for an SSD (a few MB a day; each log is capped at 6 MB), but it pushed useful messages out of the rotation.
  - Fan daemon: the per-step "Auto mode: CPU=… target=…" line and routine fan speed adjustments are DEBUG; mode, profile and safety changes stay at INFO.
  - CPU daemon: queries (STATUS, PING, GET_…, LIST_…) are logged at DEBUG; commands that change something stay at INFO.
  - GUI: its old step-by-step trace output is DEBUG; events (daemon connections, profile, keyboard and settings changes, results of actions) are logged at INFO, and messages with errors or warnings keep their level.

### Added
- **`dcc-cpu-cli --log-level <ERROR|WARN|INFO|DEBUG>`** and **`--log-level-get`**, like `dcc-fan-cli` (daemon commands `SET_LOG_LEVEL|<level>` and `GET_LOG_LEVEL`).
- Tests: CPU daemon log level and which commands are logged at which level; GUI trace output at DEBUG, events at INFO, errors still logged.

### Documentation
- README *Logs*: what is logged at which level and how to turn on the details. Man pages `dcc-cpu-cli(1)`, `dcc-fan-daemon(8)` and `dcc-gui(1)` updated.

## [1.34.2] - 2026-11-24

### Changed
- **CPU tab: note on low maximum frequencies.** A maximum is a ceiling, not a target, and many CPUs do not go below a certain speed once they have work to do, however low the maximum is. Measured on the Core Ultra 9 275HX: about 2.2 GHz on the P-cores and 1.5 GHz on the E-cores (also at 1% load), while maximums above that were kept exactly; the kernel had the lower maximum set on every core. The note is shown below *Apply values to all cores* in the per-core frequency profiles and as the tooltip of the hard limit; translated into all UI languages.

### Documentation
- README troubleshooting: *A low maximum frequency seems to be ignored*, including the X58xWNx firmware's sustained 46 W CPU power limit, which lower limits set through `/sys/class/powercap` (MSR and MMIO) do not change. The man pages `dcc-cpu-cli(1)` and `dcc-cpu-daemon(8)` explain the floor too.

## [1.34.1] - 2026-11-24

### Fixed
- **Keyboard white after standby**: on resume the `ite_829x` driver restored every key's color and then sent its built-in color mode again (the one the keyboard's color key cycles through, white by default), which painted all keys white and overwrote the stored colors, so the daemon and the GUI saw white too. The driver now only restores the stored per-key colors and brightness; it re-sends its mode only for the firmware's random color effect, which is not stored per key. Colors chosen with the keyboard's color key are stored per key as well and come back too. The package update rebuilds and reloads the module and restarts the keyboard daemon, which lights the active profile again.

## [1.34.0] - 2026-11-22

### Added
- **Help tab** between Logs and About, with the sub-tabs **README**, **Changelog** and **License**, switched like the log views. README and Changelog are Markdown and shown formatted: headings, bold, italic, `code`, lists, quotes, code blocks and tables (small tables in aligned columns, wide ones one row per line); badges and images are left out, a linked screenshot becomes a link with its caption. Links can be clicked: web links open in the browser, the README's contents line and `#` links jump to the heading, `LICENSE` and `CHANGELOG.md` switch the sub-tab, other files of the repository open on GitHub, and the Changelog's version headings open the changes on GitHub. A **search field** finds text in the shown sub-tab (Enter: next match, Shift+Enter: previous; case is ignored, the search wraps around).
- The package installs `README.md` and `CHANGELOG.md` next to `LICENSE` in `/usr/share/doc/dudes-control-center/`, where the Help tab reads them (once, when the tab is first opened). A missing file is named in the sub-tab.
- Translations of the new texts (tab names, search, messages); the documents themselves stay in English.
- Tests: the Markdown display (headings, inline formatting, lists, code blocks, tables, reference links, images, anchors), where each kind of link leads, the real README, Changelog and License load without leftover Markdown syntax, and the search; `make deb-check` checks the three files and that the packaged Changelog has an entry for the package version.

## [1.33.0] - 2026-11-22

### Added
- **Man pages** for all programs, installed with the package under `/usr/local/share/man`: `dudes-control-center(7)` (overview: components, access group, profiles, files), `dcc-gui(1)`, `dcc-fan-cli(1)`, `dcc-cpu-cli(1)`, `dcc-kbd-cli(1)`, `dcc-fan-daemon(8)` (with the safety mechanisms), `dcc-cpu-daemon(8)` (with the hard limit enforcer), `dcc-kbd-daemon(8)` and `dcc-component(8)`. They are written in roff (`man/`), get the version filled in at build time and are installed compressed; `make install` and `make uninstall` handle them too.
- `make man-check` (also in CI) checks that every page renders without groff warnings; `make deb-check` checks that all nine are in the package with the version filled in.

### Documentation
- **README**: a no-warranty disclaimer at the top; the AI credits say the application was initially coded with Bionic AI Agent and that code review, hardening, bug fixing and the final polish were done by Claude (Anthropic); screenshots of all tabs (`docs/screenshots/`); a requirements box, a contents line, a quick start, a Settings section and a screenshot at the top; `gettext` added to the build dependencies; a note on the tray icon under GNOME; shorter safety and license sections that point to COPYRIGHT.md.
- **COPYRIGHT.md**: the line about the fan curves is gone. The project's own work needs no entry in the third-party list.

## [1.32.1] - 2026-11-22

### Fixed
- **Log views: "g_utf8_validate ... failed"**: a log view read its file from an arbitrary byte (the first load starts 10 KB before the end) up to the current end, which may be a line still being written. A cut inside a multi-byte character (°, ü, ß, ...) made GTK reject the text and log an error. The views now take only complete lines (the rest is read on the next refresh) and replace invalid bytes.
- **Fan curve graph: all curve points orange**: only the first point was drawn orange; the others were filled with the outline color of the previous point and looked like gaps in the line.
- Tests for the log line handling.

## [1.32.0] - 2026-11-22

### Added
- **`dcc-kbd-cli`**: command-line tool for the keyboard backlight, like `dcc-fan-cli` and `dcc-cpu-cli`. Without options it shows the status (on/off, brightness, active profile, number of LEDs); `--on`, `--off`, `--brightness <level>`, `--color <color>` (whole keyboard in one color, not saved: `R,G,B`, `#RRGGBB` or white/red/green/blue/yellow/cyan/magenta/orange/purple), `--list-profiles` (active one marked), `--profile <name>` (activate) and `--show-profile <name>` (base color and zones). It talks to the keyboard daemon's socket, so members of the `dudes-control-center` group can use it without root; clear messages when the daemon is not running or the user lacks the group.
- Tests: the CLI against the test keyboard daemon (status, brightness, colors, profiles, on/off, invalid input); `make deb-check` checks that it is installed.

## [1.31.0] - 2026-11-22

### Added
- **UI languages: German, English (UK), Spanish, Japanese and Korean**, besides the original English (US). The Settings tab has a **Language** section above Appearance: *System default* (the desktop's language) or one of the languages, stored in `config.json`. The texts are set when the window is built, so a change takes effect after a restart; **Restart now** restarts the GUI right away (after the usual questions about unsaved changes).
- All visible texts (tabs, sections, buttons, labels, tooltips, dialogs, status messages; about 316) are translatable through gettext: `po/dudes-control-center.pot`, `po/<lang>.po`, installed as `/usr/share/locale/<lang>/LC_MESSAGES/dudes-control-center.mo`. Logs, daemon commands and the key names on the keyboard pictures stay as they are.
- The **Japanese and Korean translations were made without a native speaker's review**; the Settings tab says so. Corrections go into `po/tools/translations.py` (`make po-update` regenerates the files).
- Tests: the catalogs load (German, Spanish, Japanese, Korean, English UK spelling), "English (US)" shows the original texts, translated format strings keep their placeholders; `make deb-check` checks that all five catalogs are installed. The package build checks every catalog with `msgfmt -c`.

### Fixed
- The GUI restarted with "Restart now" is not mistaken for a second instance (same process ID).
- **Fan curve graph texts with Pango**: the axis labels and titles were drawn with cairo's simple text functions, which have no font fallback, so Japanese and Korean showed as boxes. The vertical "Fan Speed (%)" title ran into the "60%" label; it is now centered at the left edge, and the percentage labels are right-aligned next to the axis.
- The curve point list is as wide as its columns (they size themselves to their headers; fixed widths and a fixed-width scroll area cut off the translated "Fan Speed (%)"). The fan curve graph fills the rest of the row instead of always taking 1000 px.

## [1.30.0] - 2026-11-22

### Added
- **Status tab: Active Profiles** next to the Per-Core CPU Frequencies (both sections the same width): the active fan profile (with the speed while manual mode is on), the active CPU profile, the power mode (governor and EPP, as on the CPU tab) and the active keyboard profile. Updated every 2 seconds; a switched-off or unreachable component is shown as such in grey.

## [1.29.1] - 2026-11-22

### Fixed
- **About page with the logo**: the Dudes Control Center logo (from the high-resolution picture, with a transparent background so it also looks right on dark themes) sits in the middle under the application name, with the version below the name. The credits are left and right of it, each column centered on the logo: Claude and the code credits on the left, Bionic AI Agent, Linux and Clevo on the right. Below the logo come "This application was completely coded by AI", the contact and the license.
- New credit: coded with **Claude** (Claude Code) by **Anthropic**.
- The logo is installed as `/usr/share/dudes-control-center/logo.png`.

## [1.29.0] - 2026-11-22

### Added
- **Appearance setting** in the Settings tab: **Follow the system** (default), **Dark** or **Light**, stored in `config.json`. Dark and light switch the GTK theme of the app only: to the installed dark or light variant of the desktop theme (e.g. Mint-Y-Aqua and Mint-Y-Dark-Aqua), otherwise through GTK's dark-theme preference. Following the system also follows later desktop theme changes: the app watches the desktop's theme setting (`org.cinnamon.desktop.interface gtk-theme`, otherwise GNOME's) and applies a new theme right away; with Dark or Light it switches to the new theme's matching variant. The note under the setting shows the theme in use.
- **Light keyboard pictures** for all layouts: the German one as provided, UK, Spanish, Japanese and Korean made from their dark pictures with the same colors. The keyboard picture switches with the theme.
- The **fan curve graph** is drawn in dark colors on dark themes (it was always white).

### Fixed
- About page: the title and "Contact" no longer use a fixed dark blue that was hard to read on dark themes.
- Tests for the theme variants and the light pictures.

## [1.28.0] - 2026-11-22

### Added
- **Keyboard layouts: German (DE), English (UK), Spanish (ES), Japanese (JP), Korean (KR)**: the Settings tab has a layout dropdown; the keyboard picture, the key names and the clickable key areas follow it. On the first start the layout is preselected from the system's keyboard layout (`/etc/default/keyboard`: de/at/ch, gb/uk/ie, es, jp, kr), otherwise German; the choice is stored in `config.json`.
- Layouts are data now instead of a compiled-in German table: `/usr/share/dudes-control-center/layouts/<layout>/keys.csv` (key positions) and `keyboard_dark.svg` (picture, drawn with GTK's SVG loader; the package depends on `librsvg2-common`).
- **LED mapping per layout** (`keyboard_led_mapping_<layout>.csv`): German keeps the checked built-in mapping; the other layouts get one derived from it, not checked on real keyboards. Keys are matched first by name (function, navigation and modifier keys; Strg = Ctrl) when they sit at nearly the same place, the rest row by row in order, each key at most once. Every UK and Spanish key gets an LED; keys only Japanese or Korean keyboards have stay without one until the LED Wizard ran on such a keyboard: Japanese `\` (Ro), Muhenkan, Henkan, Katakana/Hiragana; Korean `\` above Enter. The Settings tab says what the mapping of the selected layout is based on. Zones and profiles are unaffected by the layout (they store LED numbers).
- Tests for all five layouts, the CSV reader, the derived mappings and the conversion.

### Changed
- The existing German LED mapping (`keyboard_led_mapping.csv`) is converted once to the German layout file; the old file stays for older versions. Keys with several LEDs are one key with several LEDs now (the old table had one entry per LED).
- `config.json` keeps all its settings when the window position is saved (it used to be rewritten with only the window position).

## [1.27.0] - 2026-11-22

### Added
- **Settings tab** (between Keyboard Backlight and Logs): switch **CPU control, fan control or the keyboard backlight** off (listed alphabetically like the tabs and the tray menu) when it does not work on the laptop or causes problems, and on again. Each switch shows whether its daemon is running. Switching asks for the administrator password (polkit, remembered for a few minutes) and takes effect right away.
- A switched-off component's daemon is stopped (CPU: also the hard-limit timer) and does not start at boot or after a package update; the GUI hides its tabs (fan: Status and Fan Profiles) and its tray submenu, does not try to reconnect, and shows "switched off" instead of a red "not connected".
- **Fan control switched off**: the fans run at 100% until the next reboot (the fail-safe), then the laptop's firmware controls them. No EC command is known that hands the fans back to the firmware earlier (checked against clevo-fan-control, fan-control and clevo-indicator); the GUI asks before switching fan control off.
- New root helper `/usr/local/sbin/dcc-component enable|disable fan|cpu|keyboard` / `status` with the polkit action `org.dudes-control-center.component`; the state is the flag file `/etc/dudes-control-center/disabled-<component>`, which the units check with `ConditionPathExists`. The package now depends on `pkexec` (or `policykit-1`).
- Tests for the flag files and package checks for the helper, the polkit action and the unit conditions.

## [1.26.0] - 2026-11-22

### Added
- **Tray menu: Keyboard Profiles**: a submenu below Fan Profiles lists the keyboard profiles, the active one marked "(Active)"; choosing one activates it, like the CPU and Fan submenus. If the Keyboard tab has unsaved changes, the unsaved-changes dialog comes first. The submenu follows every change to the keyboard profiles (create, rename, delete, activate) and appears once the keyboard daemon is connected.

## [1.25.0] - 2026-11-22

### Added
- **Zone editor: drag to mark an area**: while a zone is selected, holding the left mouse button and dragging over the keyboard picture draws a frame; on release every key whose center lies inside joins the zone (and leaves any other zone). If all of them were already in the zone, they leave it instead, like a click on a single key. A click without moving still adds or removes one key.

### Fixed
- A double-click on the keyboard picture counted as three clicks (GTK sends an extra double-click event), which could, for example, make the LED wizard skip an LED. Only real presses count now.
- Tests for the marked area.

## [1.24.4] - 2026-11-22

### Fixed
- **More compact pages, a lower window**: the About page shows title and version in one line, the credits in two columns and the contact in one line, with much less padding. The Logs tab's log views need 150 px instead of 300 px (they still fill the window). The CPU Profiles tab shows the CPU Information in two columns (temperature, load and number of CPUs left; frequencies and power mode right), half the height of the old list.

## [1.24.3] - 2026-11-22

### Fixed
- **Fan Profiles: Cancel button removed**: it only discarded unsaved curve changes, which the unsaved-changes dialog already offers (Discard Changes) when switching profiles, leaving the tab or closing the window.

## [1.24.2] - 2026-11-22

### Fixed
- **Keyboard tab layout**: the LED Wizard (its buttons and status line) moved to the right side of the Backlight section, next to Backlight Off and Brightness; it is the key-to-LED mapping, not part of the zone editor. The keyboard picture is now at the top of the Visual Zone Editor and takes only the height it needs for its width; the Zones list next to it has the same height. The picture used to be centered in all the free space, with empty areas above and below it.

## [1.24.1] - 2026-11-22

### Fixed
- **Activating a keyboard profile without colors** (no base color, no zones) now switches all keys off, the same as its preview. It used to leave the previous profile's colors on the keyboard and log "No zones to apply" as an error.
- **An active profile without colors stays dark** when the GUI closes or leaves the Keyboard tab and when the keyboard daemon starts; it lit up white. White is only used when there is no keyboard profile at all (fresh install).
- Tests for activating, restoring and starting with an empty profile.

### Security
- **Package files belong to root again**: the .deb was built without `--root-owner-group`, so every installed file - including the daemons systemd runs as root, their unit files and the ite_829x source DKMS builds as root - belonged to the user who built the package and was group-writable. That user (or any program running as that user) could replace a root daemon. The package is now built with root ownership and without group/world write; the postinst gives files and directories left by older packages back to root. `make deb-check` fails if any file in the package is not root's or is writable by group or others.

## [1.24.0] - 2026-11-22

### Added
- **Keyboard zone editor**: a keyboard profile is now a **base color** (keys in no zone) plus named **zones** (name, color, keys). A **zone list** next to the keyboard picture shows each zone with its color and number of LEDs and has **Create, Rename, Save, Delete**. While a zone is selected, clicking keys on the picture adds or removes them (a key belongs to one zone) and the preset colors color that zone; with no zone selected they color the whole keyboard (the base color, zones keep their colors), so one-colored profiles need nothing else. **Whole Keyboard** stops editing a zone; with no zone selected, clicking a key selects its zone.
- **Custom colors**: "Custom…" opens a color chooser for any color, for the zone or the whole keyboard.
- **Profile preview**: selecting a keyboard profile in the dropdown shows it on the keyboard and the picture without activating it; leaving the Keyboard tab (or closing the window) brings the active profile back.
- **Unsaved-changes dialog** for keyboard profiles (Cancel / Discard Changes / Save Changes) before switching profiles, Create, Activate, leaving the tab, closing the window or quitting, like the Fan and CPU tabs.
- Keyboard daemon: `PREVIEW` (show a profile's colors without saving), `GET_PROFILE` (a saved profile's base color and zones), `RESTORE_ACTIVE`; profiles.json stores the base color as `"base": {"r","g","b"}`.

### Fixed
- **Save writes the profile you are editing**: it copied the keyboard's current colors (usually the active profile's) into whatever profile was selected, so selecting another profile and saving mixed two profiles; after saving, the dropdown jumped back to the active profile.
- **New keyboard profiles start empty** instead of as a copy of the colors shown at that moment.
- **Deleting a profile before the active one** made the next profile active (the `[*]` moved) while the keyboard kept the old colors.
- The old zone "Base" (whole keyboard color before 1.24.0) is read as the profile's base color. The unconnected "Add Zone" / "Apply Zones" buttons are gone.
- Tests for the zone model, preview, base color, profile reading and the delete fix.

## [1.23.0] - 2026-11-22

### Added
- **CPU Profiles: unsaved-changes dialog**, like the fan curve editor: after changing the core spinners, "Apply values to all cores" or the power mode of a CPU profile, the GUI asks **Cancel / Discard Changes / Save Changes** before switching to another CPU profile, Create, Activate, leaving the CPU tab, closing the window or quitting from the tray. Discard puts the stored values back (and the stored power mode, if the change was already applied to the running profile); Cancel stays where you are.
- Changes are found by comparing the values on screen with the profile as loaded or saved, so values the GUI sets itself never count as changes, and changing a value back is not "unsaved".
- Quitting from the tray now also asks about unsaved fan curve changes (closing the window already did).
- Tests for the change detection (run with a display; skipped and listed as SKIP without one).

## [1.22.2] - 2026-11-22

### Fixed
- **New CPU profiles start in this system's Balanced mode**: the GUI always created them with the governor "schedutil". With intel_pstate in active mode (only performance and powersave), the CPU daemon logged a warning for every new profile and fell back to powersave. The GUI now asks the daemon which governors exist and uses schedutil where it is offered, otherwise powersave with the EPP balance_performance (what the built-in Balanced mode uses there).
- Tests for the choice.

## [1.22.1] - 2026-11-22

### Fixed
- **Same profile buttons in every tab**: the Fan Profiles, CPU and Keyboard tabs now all show **Create, Rename, Save, Delete, Activate**, in that order and with the same short names (before: "New Profile" / "Create Profile" / "Add", "Delete Profile" / "Remove", "Save Profile", "Activate Profile", and three different orders).
- **Fan Profiles: "Save" in the profile row** stores the curve points of the selected profile; it replaces the "Apply" button under the curve. "Cancel" stays there to discard unsaved curve changes, and the unsaved-changes dialog offers "Save Changes".
- Status messages name the new buttons ("click Save to keep it", "click Activate to use it").

## [1.22.0] - 2026-11-22

### Added
- **LED wizard: "No Key" button**: marks the lit LED as lighting no key (some LEDs of the controller have no key) and goes to the next LED. "Skip" still keeps the LED's current key.
- The wizard label shows the key each LED has now ("Click the key for LED 32 / 119 (now: no key)"), so wrong assignments are easy to spot.

### Fixed
- **Wrong keys on the picture during the wizard**: with an empty mapping (the old wizard cleared it when it started) the picture fell back to a built-in one-LED-per-key table with errors: Numpad Entf on LED 32, Numpad Einfg on LED 81, both ß and <> on LED 82, and most of the bottom row shifted. That table is replaced by a built-in LED-to-key mapping in the wizard's own format, taken from a checked wizard run on this keyboard (unused LEDs 32, 55, 73, 81, 107 light no key; Space, Backspace, Shift... have all their LEDs). It is used until a wizard mapping is saved, and nothing falls back to another table anymore.
- A keyboard daemon reconnect during a wizard run no longer reloads the saved mapping over the wizard's unsaved changes.
- Tests for the built-in mapping.

## [1.21.9] - 2026-11-22

### Fixed
- **Logs tab: live keyboard daemon log**: a new "Keyboard Backlight Log" view shows `/var/log/dudes-control-center/KBD_BACKLIGHT_DAEMON.log` like the other logs (newest message on top, updated every 0.5 s while the Logs tab is open).
- The log views are now ordered GUI Log, CPU Daemon Log, Fan Daemon Log, Keyboard Backlight Log.

## [1.21.8] - 2026-11-22

### Fixed
- **LED wizard no longer wipes the mapping**: starting the wizard cleared the whole key-to-LED mapping at once, so "Save & Finish" right after starting wrote an empty mapping, and "Cancel" did not bring it back. The wizard now starts from the existing mapping: each click reassigns only the LED asked for, Skip keeps that LED's key, and Cancel restores the mapping exactly as it was.
- **Numpad Enter on the keyboard picture**: it looked like two buttons and its lower marking went past the right edge. The key table has three entries for Numpad Enter (one per LED plus its lower half), and 1.21.7's L-shape rule took its own lower entry for a neighbour key. All entries of one key (Numpad Enter, Enter, Backspace, Shift, ...) are now drawn and selected as one key, and only a key that really sits to the left makes a key L-shaped.
- Tests for key groups and the Numpad Enter shape.

## [1.21.7] - 2026-11-22

### Fixed
- **Keyboard picture: the Enter key no longer covers the '#' key**. Enter spans two rows and was stored as one rectangle, so its colored/selected overlay reached into the '#' key, and clicking that part of '#' selected Enter. Keys spanning two rows are now L-shaped where a key sits beside their lower half (ISO Enter next to '#'), for drawing and clicking; other tall keys (Numpad +, Numpad Enter) stay rectangles.
- Selected keys get their green outline again (the outline was drawn after the fill had already used up the shape, so it never appeared).
- Test for the key shapes.

## [1.21.6] - 2026-11-22

### Fixed
- The daemon status lines of the Fan Profiles and CPU Profiles tabs were 8 pixels lower than the Keyboard tab's; all three are at the same height now (12 px top margin in all three tabs).

## [1.21.5] - 2026-11-22

### Fixed
- Status tab: removed the "Fan Status & Manual Control" heading at the top (it had no function and only took space; no other tab has one).

## [1.21.4] - 2026-11-22

### Fixed
- Fan Profiles tab: the "Apply Changes" button is now called **Apply** and sits next to **Cancel** instead of at the far right edge.

## [1.21.3] - 2026-11-22

### Fixed
- **Keyboard tab is more compact**: above the keyboard picture there was an always-empty 50-pixel area (reserved for zone editors that are not built yet) and an empty LED wizard status line. Both took space and made the window taller than needed. The area is no longer shown (it stays reserved for the coming zone configuration with "Add Zone" / "Apply Zones"), and the wizard status line only appears while the LED wizard is used.

## [1.21.2] - 2026-11-22

### Fixed
- Fan Profiles tab: removed the "Fan Profiles" heading at the top (it repeated the tab name and only took space).

## [1.21.1] - 2026-11-22

### Fixed
- **Daemon status in every tab**: the Fan Profiles and CPU Profiles tabs now show the connection to their daemon at the top, like the Keyboard tab ("Fan Daemon Status", "CPU Daemon Status", "Keyboard Daemon Status"). A disconnected daemon is shown in **red** ("... daemon not connected"); the lines update every 2 seconds.
- **The GUI reconnects to the CPU daemon**: after the CPU daemon was restarted or updated, the CPU tab stayed disconnected until the GUI was reopened (the keyboard connection had the same problem until 1.18.6). The CPU refresh timer now reconnects and reloads the power modes, core count, hard limit and profiles. It also runs when the GUI is started while the CPU daemon is not running (before, the timer was only started if the daemon was reachable at startup).

## [1.21.0] - 2026-11-22

### Changed
- **Curve Editor and Fan Profiles are one tab: "Fan Profiles"**. A single dropdown lists all fan profiles, with the one in use marked "(Active)". Next to it: **Activate** (makes the selected profile control the fans), New, Rename and Delete. Below: the curve points and graph of the selected profile with Add/Delete Point and Apply Changes/Cancel, as before. The radio list with its separate Apply/Cancel buttons is gone, so there is only one place to pick a profile. The manual mode warning and "Disable Manual Mode" moved into this tab; Activate is disabled in manual mode.
- Refreshing the list keeps the selected profile instead of jumping to the active one (as in the CPU tab since 1.20.2); Activate asks about unsaved curve changes first.

### Fixed
- **Logs tab refreshes again**: its auto-refresh checked for the wrong tab number since the Keyboard tab was added, so the logs only refreshed while the Keyboard tab was open. Tab numbers are now named constants.

## [1.20.4] - 2026-11-22

### Fixed
- **Choosing a power mode for the active profile applies it right away**: since 1.17.1 the power mode list only edited the loaded profile (stored on Save, applied on Activate). Because a profile is always loaded, choosing a mode never changed the CPU. Now, if the loaded profile is the active one, the mode is applied immediately (governor and energy preference only; the profile's frequency limits stay) and the profile is marked as changed - **Save** keeps the mode in the profile. For a profile that is not active, choosing a mode still only edits it.
- New CPU daemon command `SET_POWER_MODE|<mode>`: sets only governor and EPP of a power mode. `APPLY_GOVERNOR` also resets every core's maximum frequency to the hard limit, which would override the active profile's per-core limits.
- Tests for `SET_POWER_MODE` (8 suites, 194 checks).

## [1.20.3] - 2026-11-22

### Fixed
- **CPU tab shows the power mode the CPU really runs**: "Active Governor" always said "Balanced", because the CPU daemon reported its internal default mode (set at startup) instead of what was applied by a profile or the power mode list. It now reads cpu0's governor and energy preference from the system and shows the matching mode with the raw values, e.g. `Performance (performance)` or `Balanced (powersave, balance_performance)`. The label is now "Active Power Mode".
- The CPU daemon's `STATUS` reports the real mode in `ACTIVE_GOVERNOR` and adds `GOVERNOR` and `EPP`; `dcc-cpu-cli` shows the real mode too.
- Tests for the reported mode after switching modes (8 suites, 192 checks).

## [1.20.2] - 2026-11-22

### Fixed
- **CPU tab no longer jumps to the active profile after saving**: reloading the profile list always selected the active profile (`[*]`) and loaded its values into the core grid; after saving, only the dropdown was switched back, so the tab showed (or briefly showed) another profile, and the dropdown and the core values could disagree. The list reload now takes the profile to stay on: saving and renaming keep the edited profile, switching back to the CPU tab keeps the profile you had selected (the active one on the first visit).

## [1.20.1] - 2026-11-22

### Fixed
- **CPU tab (and keyboard actions) much faster**: the GUI could not tell where a reply from the CPU or keyboard daemon ended, so after every reply it waited until the connection had been quiet for 200 ms. Loading a CPU profile sends 4-6 commands and saving more, which added up to a second or more; each key color change cost about 0.6 s. The daemons now end every reply with a NUL byte as end marker and the GUI stops reading there: a command takes about 0.1 ms instead of 200 ms. The GUI also waits up to 3 s for a slow command instead of giving up after 200 ms (which could leave a late reply to be read as the answer to the next command), and still works with older daemons that send no marker.
- Test: CPU command round trip under 50 ms (measured 0.1 ms) (8 suites, 189 checks).

## [1.20.0] - 2026-11-22

### Added
- **Keyboard brightness slider** in the Keyboard tab (0-10). It sets the keyboard's hardware brightness, on top of the per-key colors.
- **The desktop's keyboard brightness slider works** (e.g. Linux Mint's battery/power applet, through UPower): it changes the same brightness. The GUI slider follows it within a few seconds, and the keyboard daemon remembers the level from either slider for the next start.
- Keyboard daemon: `SET_BRIGHTNESS <0-10>`, `GET_BRIGHTNESS` (`BRIGHTNESS <level> MAX <max>`), `STATUS` reports `BRIGHTNESS` and `BRIGHTNESS_MAX`; the level is stored in `/var/lib/dudes-control-center/kbd_brightness`.

### Changed
- **Keyboard driver `ite_829x`: hardware brightness restored as in tuxedo-drivers**. The modified driver reported a range of 0-255 but always sent full brightness to the keyboard, so writing the brightness (what the desktop slider does) had no effect. It now passes the brightness (0-10, `max_brightness` 10) to the keyboard again. Unlike tuxedo-drivers it starts at full brightness instead of 0. One key's brightness applies to the whole keyboard, so desktop sliders that control a single LED device work.
- The keyboard daemon no longer dims by scaling the colors; brightness is the hardware setting.
- **After upgrading from an older version, log out and in once**: the desktop's power daemon (Cinnamon's `csd-power`) reads the keyboard's brightness range at login and otherwise keeps using the old 0-255 range, so its slider only switches between off and full.
- `postinst` restarts UPower after loading the rebuilt driver, because the keyboard LED devices are recreated and UPower would keep using the old ones (the desktop slider then failed with "error reading brightness").
- GUI: the "Backlight Power" frame is now "Backlight" (brightness and off switch).
- Tests: brightness commands, limits, a change from outside (desktop slider), restore after a restart; package check for the UPower restart (8 suites, 187 checks).

### Documentation
- `LICENSE` contains only the GPL version 2 text, so GitHub recognizes the license; the copyright statement and the third-party origins are in `COPYRIGHT.md`.


### Documentation
- **`LICENSE` holds only the GPL version 2 text**; the license statement and the origins of the third-party code moved to `COPYRIGHT.md`.
## [1.19.4] - 2026-11-22

### Fixed
- **The project has a license: GNU GPL version 2 (GPL-2.0-only)**. The fan control code (Embedded Controller access) was imported from [fan-control](https://github.com/steiiin/fan-control) by steiiin, which has no license file but is a fork of [clevo-fan-control](https://github.com/agramian/clevo-fan-control) by agramian, licensed GPL-2.0 (itself based on Clevo Fan Control Indicator by AqD and fanctrl.c by Jonas Diemer). Code derived from it must stay GPL-2.0, so the whole project is now GPL-2.0. The README previously only said to "refer to the original project for its license terms".
  - `LICENSE` at the top of the repository: license statement, third-party origins (fan code chain, TUXEDO keyboard driver; the fan curves and the curve editor are the project's own work) and the full GPL version 2 text.
  - `SPDX-License-Identifier: GPL-2.0-only` in all source files, scripts, tests and maintainer scripts; `src/dcc-common.c` names the origin of the EC code. The TUXEDO driver keeps its GPL-2.0-or-later header.
  - The package installs a machine-readable `/usr/share/doc/dudes-control-center/copyright` (project GPL-2.0-only with the fan code origin, driver GPL-2.0+ by TUXEDO Computers) and `LICENSE`.
- **Credits**: README and the About page credit the whole fan code chain (steiiin, agramian, AqD, Jonas Diemer) instead of only fan-control, and the About page states the license.
- The package check verifies the copyright file and the installed license.

## [1.19.3] - 2026-11-22

### Fixed
- **Correct attribution of the keyboard driver**: `drivers/ite_829x.c` was presented as written by this project ("Dudes Keyboard LED Control", also as `MODULE_AUTHOR`). It is the ITE 829x driver from **[tuxedo-drivers](https://github.com/tuxedocomputers/tuxedo-drivers)** by **TUXEDO Computers GmbH** (copyright 2019-2023, GPL-2.0-or-later), modified for this project. The source header carries TUXEDO's copyright again and says where it comes from, `MODULE_AUTHOR` is TUXEDO Computers GmbH (shown by `modinfo ite_829x`), and the description names tuxedo-drivers.
- **License**: `drivers/LICENSE` states origin, copyright and GPL-2.0-or-later with the full GPL version 2 text; `drivers/README.md` explains the origin. The package installs the license with the driver source (`/usr/src/ite_829x-<version>/LICENSE`) and as `/usr/share/doc/dudes-control-center/copyright`.
- **Credits**: README (components, hardware, thanks, license, references) and the GUI's About page credit TUXEDO Computers for the driver, with a link to tuxedo-drivers.
- The package check verifies that the TUXEDO copyright and the GPL text are shipped with the driver.

## [1.19.2] - 2026-11-22

### Fixed
- **Fan percentage no longer computed from the RPM**: the GUI and CLI calculated it with fixed maximums measured on one laptop (6022 RPM CPU fan, 5859 RPM GPU fan). That only fits those fans (other models, dust and age change the maximum), RPM is not proportional to the duty, and the GUI rounded differently from the CLI. The percentage is now the fan duty, shown next to the measured RPM: `CPU Fan: 3500 RPM (54%)`.
- **Where the duty comes from**: the EC's duty registers (`0xCE`/`0xCF`) where the EC keeps them up to date. Some ECs - including the test laptop, which takes fan speeds through EC command `0x99` - leave these registers at 0 while the fans spin; a 0 at 300 RPM or more is therefore not believed, and the fan daemon reports the duty it set instead (logged once). The CLI, which reads the EC directly, shows only the RPM in that case.
- The fan daemon's `STATUS` reports `CPU_FAN_DUTY` and `GPU_FAN_DUTY`; the GUI and CLI format both fans the same way. The fixed maximum RPM values and the GUI's duplicate formula are removed.
- Tests for the fan text, the plausibility check and the new `STATUS` fields (8 suites, 178 checks).

## [1.19.1] - 2026-11-22

### Fixed
- **GUI crashed when a link on the About page was clicked twice**: the link's URL was freed on every left click although it belongs to the link, so the next click used freed memory and freed it again (glibc aborted the GUI with "double free"). Clicking quickly made it likely. The URL is now freed once, when the link widget is destroyed. Only a single left press opens the link, so a double click no longer opens two browser tabs.
- Test: repeated clicks on a link under AddressSanitizer (8 suites, 172 checks).

## [1.19.0] - 2026-11-22

### Changed
- **Short names for commands and services: `dcc-`** instead of `dudes-control-center-`. The application is still called Dudes Control Center.

  | Before | Now |
  |---|---|
  | `dudes-control-center-gui` | `dcc-gui` |
  | `dudes-control-center-fan-cli` / `-cpu-cli` | `dcc-fan-cli` / `dcc-cpu-cli` |
  | `dudes-control-center-fan-daemon` / `-cpu-daemon` (programs and services) | `dcc-fan-daemon` / `dcc-cpu-daemon` |
  | `dudes-control-center-kbd-backlight-daemon` (program and service) | `dcc-kbd-daemon` |
  | `dudes-control-center-hard-limit-enforcer` (service and timer), `-enforce` (script) | `dcc-hard-limit-enforcer`, `dcc-hard-limit-enforce` |
  | sockets `/run/dudes-control-center-{fan,cpu,kbd}.sock` | `/run/dcc-{fan,cpu,kbd}.sock` |
  | source files `src/dudes-control-center-*` | `src/dcc-*` |

  **Unchanged** (data and identity): `~/.config/dudes-control-center/`, `~/.cache/dudes-control-center/`, `/etc/dudes-control-center/`, `/var/lib/dudes-control-center/`, `/var/log/dudes-control-center/`, the `dudes-control-center` group, the package name, the menu entry and icon.
- **Upgrade**: a new `preinst` stops and disables the old services while their files still exist (the fan service's fail-safe sets the fans to 100% until the new daemon runs); `postinst` removes what is left of them and starts the new services. The old commands `dudes-control-center-gui`, `-fan-cli` and `-cpu-cli` stay as links to the new ones for now, so autostart entries and scripts keep working.
- **Packaging**: the maintainer scripts are real files in `packaging/` (version and group filled in by `make deb`) instead of long `printf` lines in the Makefile.

### Added
- **Package check** `make deb-check` (`tests/check_deb.sh`, run in CI): all programs and units present, every service and the menu entry start a program that is in the package, no leftover old names except the compatibility links, maintainer scripts valid and complete (33 checks).

### Fixed
- CPU daemon: the intended 31-character limit of the command word is written into the format (`%.31s`), so the test build has no warning either. No change in behavior.

## [1.18.8] - 2026-11-22

### Fixed
- **No compiler warnings**: the 22 remaining warnings of a full build are fixed:
  - Possible text truncation: CPU daemon command word, per-core frequency labels in the GUI, LED paths in the keyboard daemon. Bounded copies or dynamically sized strings now.
  - Keyboard zone list: the write position mixed signed and unsigned sizes and could step past the end of the buffer if `snprintf` truncated. It is clamped now.
  - Deprecated GTK stock buttons in the Keyboard tab replaced by "Add" / "Remove" labels.
  - Unused variables, parameters and functions removed (including the never-used `disconnect_from_keyboard_daemon` and `condition_type_from_string`), and an always-false brightness check.
- **CI fails on new warnings**: GitHub Actions builds with `-Werror` (`make all EXTRA_CFLAGS=-Werror`).

## [1.18.7] - 2026-11-22

### Fixed
- **Keyboard LEDs are numbered by name**: the keyboard daemon numbered the LEDs in the order `/sys/class/leds` lists them (a hash order: LED 0 was `rgb:kbd_backlight_59`), and the LED wizard mapping and keyboard profiles depended on that order. Now LED N is `rgb:kbd_backlight_N` (the base `rgb:kbd_backlight` is 0), which also follows the physical key order (Esc = 0, F1 = 1, ...).
- **Existing data is converted once**: on its first start the daemon converts keyboard profiles (`"led_numbering": "name"` in `profiles.json`) and the LED wizard mapping (`numbering=name` in the CSV header) from the old numbering, so the wizard does not need to be run again. The GUI's built-in key table uses the new numbering too.
- Tests for the numbering and the one-time conversion (8 suites, 171 checks).

## [1.18.6] - 2026-11-22

### Fixed
- **Opening the GUI no longer turns the keyboard backlight on**: the GUI sent `TURN_ON` at every start, which undid "Backlight Off" and, before 1.18.0, replaced the colors with white. The GUI now only reads the daemon's state and shows it on the **Backlight Off** switch.
- **"Backlight Off" survives restarts and reboots**: the keyboard daemon remembers it (`/var/lib/dudes-control-center/kbd_backlight_off`) and stays off when it starts. Otherwise it restores the active profile's colors, or white if the profile has none (this used to depend on the GUI being opened).
- The Backlight Off switch follows the real state: choosing a color, activating a profile with colors or finishing the LED wizard switches the light on, and the switch now shows that. `STATUS` reports `IS_ON=1` after a restored profile.
- **The GUI reconnects to the keyboard daemon**: after the daemon was restarted or updated, the GUI stayed disconnected and silently skipped keyboard actions ("not connected, skipping"). It now reconnects when a keyboard action finds the connection gone (and resends the command), and checks the connection every 6 s, which also keeps the Backlight Off switch in sync.
- GUI commands to the daemons no longer risk a `SIGPIPE` when a daemon has gone away (`send` with `MSG_NOSIGNAL`).
- The keyboard daemon logs read-only polling commands (`STATUS`, `GET_*`, `LIST_*`, `PING`) only at DEBUG level.
- `apt purge` also removes `/var/lib/dudes-control-center`.
- Tests for the off state, start-up lighting and the GUI reconnect (8 suites, 167 checks).

### Documentation (since 1.18.5)
- README rewritten for the current state: all components (CPU and keyboard daemons, `ite_829x` DKMS module, hard-limit enforcer), installation from the release `.deb`, the GUI tabs, per-key lighting and the LED wizard, CPU power modes, manual fan mode down to 0% and the emergency handover, configuration and which user's `profiles.json` the daemons use, log files, building and testing, troubleshooting. Removed outdated parts (version 1.0 badge, GTK4, 10% minimum, old log names, running daemons by hand).


### Documentation
- **README rewritten** for the current state of the project (components, installation, GUI tabs, safety features, configuration, troubleshooting).
## [1.18.5] - 2026-11-22

### Fixed
- **Keyboard daemon serves several clients at once**: every new connection closed the previous one, so the CLI, a script or a second GUI window disconnected the GUI from the keyboard daemon (the CPU daemon had the same bug until 1.16.4). Up to 10 clients are served now.
- **Keyboard commands are newline-framed**: a command that arrived in two pieces was lost or cut in half - more likely since commands can be up to 4 KB (1.18.0). Commands now run once their newline arrives; a command without a newline runs after a 200 ms pause, as before. A client that stops reading responses is disconnected instead of blocking the daemon.
- Test suite covers both (8 suites, 158 checks).

## [1.18.4] - 2026-11-22

### Fixed
- **No heat cycle after an emergency in manual mode**: when the 95°C emergency override ended, the fan daemon went back to the manual speed. At a low speed such as 0% the CPU heated up to 95°C again (on the test laptop 73 -> 95°C in about 80 s), so the fans would cycle between off and full speed. Now an emergency ends manual mode as soon as it starts: the fans run at 100% until it clears (below 90°C), then follow the fan curve (auto mode). The GUI switches to auto and says why at the moment the fans speed up. A manual speed set during the emergency also hands over to auto when it clears. After a sensor failure (not overheating) the manual speed is still restored.
- **Manual and auto mode changes are logged by the fan daemon** (`Manual mode: fan speed N%`, `Auto mode on/off`, and the emergency handover), so the daemon log shows what the fans were told to do.
- Fan daemon `STATUS` reports `EMERGENCY_AUTO=<count>`.
- Tests for the handover (8 suites, 153 checks).

## [1.18.3] - 2026-11-22

### Fixed
- **Manual fan mode can go down to 0% (fans off)**: the GUI's minus button stopped at 10%, although the fan daemon and the CLI already accept 0%. The fail-safes still apply at 0%: the fans switch to 100% at 95°C or when a temperature sensor fails, and back to the manual value when it clears. The status line says so when the fans are stopped.
- Manual mode: the speed shown when switching it on now has a `%` sign like the +/- buttons; an odd speed (e.g. 37%) steps down to the next 10%.
- CLI help: `--set` accepts 0,10,...,100.
- Tests for the manual speed steps (8 suites, 149 checks).

## [1.18.2] - 2026-11-22

### Fixed
- **CPU daemon loaded its profiles twice at startup**: `cpu_control_init()` and the daemon's `main()` both loaded the custom profiles and the hard limit, so every message and warning about them (e.g. an unavailable governor) appeared twice in the log. They are loaded once now; SIGHUP still reloads them.
- **False "Could not load saved profiles, using defaults" warning at every start**: the power modes (Performance / Balanced / Power Save) are built in and never loaded from disk, but a leftover stub always reported a failed load. Removed; the log now says how many built-in power modes are available.
- Tests check the startup log for both (8 suites, 144 checks).

## [1.18.1] - 2026-11-22

### Fixed
- **No more hard-coded `/home/dude`**: the fan, CPU and keyboard daemons and the hard-limit enforcer read `profiles.json` from `/home/dude/.config/...`, so the app only worked for a user named `dude`. They now find the desktop user like this (first match wins):
  1. `DCC_PROFILES_PATH` (absolute path, e.g. in a systemd drop-in),
  2. the user in `/etc/dudes-control-center/user`, written by the package when it is installed with `sudo` (kept on upgrades, removed on purge),
  3. the first member of the `dudes-control-center` group,
  4. the user with uid 1000.

  Root and unknown users in the user file are refused. The chosen path is logged once (`[CONFIG] Using ...`).
- The hard-limit enforcer service no longer sets `HOME=/home/dude`.
- The tray icon's development fallback looks next to the executable instead of an old project path; `restart-daemon.sh` uses its own folder.
- Test suite: lookup of the profiles path (8 suites, 140 checks).

## [1.18.0] - 2026-11-22

### Added
- **Per-key keyboard lighting**: select keys on the keyboard picture in the Keyboard tab, then click a color - exactly those keys light up in that color and the other keys keep theirs. With no keys selected, a color applies to the whole keyboard (as before). **Save Profile** stores the per-key colors in the keyboard profile, **Activate Profile** brings them back. A new **Clear selection** button deselects all keys.
- The keyboard picture shows every key in its current color.
- The keyboard daemon restores the active profile's colors when it starts (after a reboot or update), and turning the backlight back on restores the per-key colors instead of switching to plain white.
- New daemon command `SET_KEYS_COLOR::<R,G,B>::<led,led,...|all>`: keys of the same color share one zone (named after the color), keys leave their old zone when recolored, and zones left empty are removed.
- Test suite: end-to-end test of the keyboard daemon against a fake 120-LED `/sys/class/leds` (7 suites, 132 checks). Socket, LED directory, log directory and profiles path can be overridden at build time.

### Fixed
- **Keyboard commands are no longer limited to 256 bytes**: the daemon cut longer commands off, so a list of many LEDs (zones, per-key colors) lost keys. Commands up to 4 KB are accepted now (the GUI side had the same limit).
- **Keyboard daemon could hang on shutdown**: its signal handlers wrote to the log, which is not safe inside a signal handler and could deadlock the daemon when stopped (found by the new test). They only set flags now, as in the CPU daemon since 1.16.4.
- A keyboard profile without colors can be saved (it was refused with "No zones to save").
- Loading keyboard profiles: zones and key counts beyond the limits are skipped instead of leaving gaps.

### Note
- Clicking a key in 1.17.3 only changed the selection in the GUI; nothing was sent to the keyboard. The 1.17.3 entry is corrected below.

## [1.17.3] - 2026-11-22

### Fixed
- **Keyboard tab: clicking a key now selects the right LEDs in the GUI** (the selection was not sent to the keyboard yet; per-key lighting came in 1.18.0): the canvas always used a built-in key-to-LED table, even after the LED wizard had saved your own mapping (`keyboard_led_mapping.csv`). For 29 keys the table pointed at a different LED than the wizard mapping, and keys lit by several LEDs (Space, Enter, Backspace, ...) selected only one. Clicks and highlights now use the wizard mapping when it exists (all LEDs of a key; clicking again deselects them) and the built-in table only without one.
- **Key tables were inconsistent**: the built-in LED table had 122 values for 120 slots (the compiler dropped two), while there are only 113 key names and positions; the last 7 "keys" were empty entries. All three tables now have exactly 113 entries (`KBD_NUM_KEYS`).
- **Rename keyboard profile**: the "name already exists" error dialog was passed to `gtk_dialog_run` with the wrong type.
- **`ite_829x` reports its version**: the module had no `MODULE_VERSION`, so `modinfo` and the install output showed none. "make deb" now builds it with the package version.
- **CI**: `actions/upload-artifact` v5 -> v6 (v5 still targets the deprecated Node.js 20).
- Tests cover the keyboard key/LED lookup (110 checks).

## [1.17.2] - 2026-11-22

### Fixed
- **Build outputs are no longer tracked in git**: `dudes-control-center-cpu-cli` and `dudes-control-center-kbd-backlight-daemon` were committed binaries, so every build showed them as modified; old `.deb` packages (1.8.0-1.13.1) were committed in `debs/`. They are removed from the repository (local files are kept) and `.gitignore` now covers all six binaries, `debs/` and `*.deb` (tested packages are attached to GitHub releases), Python bytecode from the tests and kernel module build output in `drivers/`. Older commits still contain them; the history is not rewritten.
- **CI**: `actions/checkout` and `actions/upload-artifact` updated from v4 to v5 (v4 runs on the deprecated Node.js 20).

## [1.17.1] - 2026-11-22

### Fixed
- **Power modes work with `intel_pstate` (Balanced restored)**: the CPU daemon offered Performance, Balanced (`schedutil`) and Power Save, but `intel_pstate` in active mode (common on Intel laptops) only has the `performance` and `powersave` governors. Choosing "Balanced" failed silently, and profiles saved with it stored `schedutil`, so their governor never applied. A power mode is now a governor plus the CPU's energy performance preference (EPP), like the power profiles of Mint/GNOME/Windows:
  - **Performance**: `performance` governor.
  - **Balanced**: `schedutil` where available, otherwise `powersave` + EPP `balance_performance`.
  - **Power Save**: `powersave` + EPP `power`.

  Modes are only offered when the system supports them. EPP is stored per policy and per profile (`"epp"` in `profiles.json`, `governor:epp` in the protocol).
- **The CPU daemon no longer forces full speed**: it set intel_pstate `min_perf_pct = 100` at every start (keeping every core near its maximum frequency regardless of load), and forced EPP `performance` at startup, on every profile apply and on every hard-limit change. That made Balanced and Power Save meaningless. EPP is now set by the active power mode only, and a `min_perf_pct` of 100 left behind by older versions is reset once to the driver's minimum.
- **Profiles from older versions keep working**: a profile naming an unavailable governor uses the closest available mode (`schedutil` → Balanced, `powersave` → Power Save), with a warning at startup and on apply. Saving stores only available governors/EPPs, so profiles are corrected the next time they are saved.
- **GUI**: the "Select Profile" list is now "Power mode". With a per-core profile loaded it shows that profile's mode and changes it for that profile (stored on Save, applied on Activate) instead of switching the whole system immediately.
- Tests cover power modes, EPP handling, `min_perf_pct` reset and the GUI mode matching (104 checks).

## [1.17.0] - 2026-11-22

### Added
- **Automated test suite (`make test`)**: 6 suites, 82 checks, built with AddressSanitizer + UBSan. They cover the fixes from 1.16.1–1.16.4: the fan daemon response overflow, fan safety logic (mocked sensors/EC), socket authorization and symlink-safe file I/O, the real CPU daemon against a fake 24-core 5.3 GHz sysfs, and GUI profile saving and log routing against a fake fan daemon. No root or hardware needed; everything runs in temporary directories. See `tests/README.md`.
- **GitHub Actions CI** (`.github/workflows/ci.yml`): on every push and pull request it builds all applications, runs the test suite and builds the `.deb` (uploaded as a build artifact). Logs of failing tests are uploaded too.
- Socket paths in the GUI and CPU headers can be overridden at build time (used by the tests).

### Removed
- Obsolete v1.0 tests (`test.sh`, `tests/test_gui.py`, `tests/TEST_SUMMARY.md`): they used a `/tmp` socket path and an old project folder and no longer worked.

## [1.16.4] - 2026-11-22

### Fixed (CPU frequency control)
- **Frequencies above 4.29 GHz overflowed**: all frequencies were stored as 32-bit Hz. The CPU daemon, CLI and GUI now use 64-bit Hz throughout. The IPC protocol and `profiles.json` (both in Hz) are unchanged. On a 5.3 GHz CPU, `cpuinfo_max_freq` used to read as ~1.0 GHz, and hard limits above 4.29 GHz were impossible.
- **The hard limit also acted as a floor**: every 5 s the daemon raised each core's max to the hard limit, undoing lower per-core values from the active profile. The target per core is now the profile's value, capped by the hard limit (the hard limit itself if the profile sets none). Values are still re-applied every 5 s if something else changes them, but the hard limit is never exceeded. The enforcement log line only appears when something actually changed.
- **Only ~10 of 24 cores were saved**: the GUI cut CPU commands at 256 bytes, so `SAVE_CUSTOM_PROFILE` lost the remaining cores and left a truncated number in the last one (seen as "3 Hz" for core 10 in existing profiles). Commands are now unlimited in the GUI, and up to 8 KB in the daemon (enough for 64 cores).
- **Corrupt per-core values are ignored**: values below a core's hardware minimum (e.g. those truncated numbers) are treated as "not set", with a warning in the log, instead of pinning the core at its lowest frequency. **Existing profiles should be re-saved in the GUI** so that every core gets its intended value.
- **CPU daemon served only one client**: a new connection (e.g. the CLI) orphaned the GUI's connection and leaked its descriptor. The daemon now serves up to 10 clients with newline-framed commands, non-blocking sends, and `select()` instead of polling every 100 ms. Commands without a trailing newline (older scripts) still work after 200 ms. The CLI now sends a newline.
- **Profile minimum frequencies are enforced in both directions**: the daemon only ever raised a core's minimum, so stale higher minimums stayed in place (found in testing: cores 11–23 kept a 3.6 GHz minimum after the profile was re-saved with 0.8 GHz). Cores without a profile minimum are left alone.
- CPU daemon signal handlers only set flags; SIGHUP reloading runs in the main loop instead of inside the signal handler.
- `log_write` is now format-checked by the compiler; this found the 22 mismatched `%u` frequency formats fixed above.

## [1.16.3] - 2026-11-22

### Fixed
- **Saving fan/CPU settings erased the keyboard profiles**: the GUI rebuilt `profiles.json` from scratch with only the fan and CPU sections. It now merges into the existing file. `keyboard_profiles` and any other keys are preserved. A section is only replaced when the daemon returned it completely; if the fan or CPU daemon is unreachable, or a response is incomplete, the saved section is kept (before, an empty CPU section and no hard limit were written). An unparsable file is never overwritten. The hard limit is carried over if the spinner is unavailable. Writes are atomic (temp file + rename).
- **GUI log was nearly empty (Rule R2)**: all GUI output (`g_print`, `g_printerr`, GLib/GTK warnings) now goes to `~/.cache/dudes-control-center/logs/GUI.log` with proper levels, and is still echoed to a terminal if the GUI was started from one. Identical repeated messages (periodic status refresh) are logged at most once per minute. New `--debug` option for DEBUG-level detail. Startup logs the version.
- GUI never read `FAN_DUTY` from the fan daemon status (compared 11 characters of a 9-character key).
- Keyboard off-switch handler returned no value when the keyboard daemon was not connected (undefined behaviour).

## [1.16.2] - 2026-11-21

### Fixed (Fan safety)
- **Sensor failure now triggers the fail-safe**: after 2 consecutive invalid CPU temperature readings (~10 s) the fans are held at 100% in auto *and* manual mode until valid readings return. Before, the fan just stayed at its last speed. EC reads that time out are now reported as errors instead of returning a stale byte.
- **Emergency temperature override**: at 95°C or more (CPU or GPU) the fans go to 100% in any mode, including manual 0%. They stay there until the temperature drops below 90°C, then the previous setting is restored.
- **No more fixed 20% fallback**: if the active profile is missing or has no curve points, the daemon uses the built-in safe curve. Activating a profile without points is refused. Deleting a profile keeps the active profile correct; deleting the active one switches to "Default". An invalid saved active index falls back to profile 0.
- **Watchdog replaced**: the old check ran inside the loop it watched, used wall-clock time, and shut the daemon down after suspend/resume or a clock change. The daemon now pings the systemd watchdog (`WatchdogSec=30`); if it hangs, systemd restarts it. The unit's new `ExecStopPost=` sets the fans to 100% through the EC whenever the daemon stops for any reason (crash, watchdog kill, stop, upgrade). Loop stalls are measured with the monotonic clock and only logged.
- **Signal handling**: SIGTERM/SIGINT handlers only set a flag; the fans-to-100% fail-safe runs after the main loop (any mode, not just auto).
- **Clients can no longer stall fan control**: client sockets are non-blocking, and a client that stops reading responses is disconnected. All client slots are now polled (clients in higher slots were ignored after a disconnect). Pipelined commands no longer corrupt each other.
- The control step runs on a fixed 5 s monotonic timer instead of every 5th loop iteration (which ran faster while the GUI was polling).
- Curve evaluation no longer sorts the stored profile in place, so point indices used by the GUI stay stable.
- A failed EC write is logged and retried, instead of being reported as the new fan duty. `SET_AUTO 0` keeps the current speed instead of jumping to an old manual value.
- `STATUS` reports `FAILSAFE=1` while a safety override is active.

### Fixed (Packaging)
- **Keyboard module (DKMS) was never rebuilt on install**: the packaged `dkms.conf` said version 1.15.0 while the source was installed as a newer version, so `dkms add` failed silently. The deb now writes the package version into `dkms.conf`. `postinst` unregisters other module versions (including broken leftovers), installs with `--force`, then unloads the old module and loads the new one, and prints the loaded module's version and path.

## [1.16.1] - 2026-11-21

### Fixed (Security)
- **Stack buffer overflow in the fan daemon**: `GET_PROFILE` could write past its response buffer once a profile had about 32 or more curve points. Any local user could trigger it. The response is now built with strict bounds, and the response buffer was enlarged so a full 50-point profile fits. `LIST_PROFILES` and the keyboard daemon's `LIST_LEDS`/profile list use the same bounded pattern. The CPU daemon's `GET_AVAILABLE_GOVERNORS` no longer overflows or leaks, and `SET_CORE_*` rejects negative CPU ids.
- **Socket access control**: the fan, CPU and keyboard daemons now check the connecting process (`SO_PEERCRED`). Only root and members of the new `dudes-control-center` group may send commands. Others get `ERROR Permission denied` and are disconnected; a rejected connection no longer kicks out the GUI's connection. Group membership is read on every connection, so no re-login is needed. The deb `postinst` and `make install` create the group and add the installing user (`SUDO_USER`/`PKEXEC_UID`). The keyboard socket mode changed from 0777 to 0666.
- **Root no longer reads/writes `profiles.json` as root**: the daemons access the file with the identity of the config directory's owner (`setfsuid`). They never follow a symlink at the file and refuse a symlinked config directory. Writes are atomic (temp file + fsync + rename). Before, a symlink could redirect root's writes to any system file. If the existing file is not valid JSON, the daemons no longer overwrite it (that used to wipe other sections). Removed the unused CPU writer that would have replaced the whole file.
- **Hard-limit enforcer script**: now reads `profiles.json` as the directory owner (`setpriv`) and logs to `/var/log/dudes-control-center/HARD_LIMIT_ENFORCER.log` instead of writing as root into `~/.cache`. It validates the parsed limit and only logs when it changed something.
- Daemons ignore `SIGPIPE`, so a client that disconnects early can no longer kill them. When all fan-daemon client slots are full, the extra connection is closed instead of leaked.
- Parse errors on `profiles.json` no longer copy file contents into the daemon log.

## [1.16.0] - 2026-11-21

### Added
- **Visual Zone Editor**: Added a GTK/Cairo canvas in the Keyboard Backlight tab that displays the keyboard schematic (dark variant). Users can click keys to select/deselect LEDs for zone assignment. Selected keys are highlighted with a green overlay.
- **LED Wizard**: Step-by-step wizard to assign each of the 120 LEDs to a key position on the keyboard schematic. The wizard lights up the current LED in cyan using the hardware, highlights the clicked key on the canvas, and persists the mapping to a CSV file (`~/.config/dudes-control-center/keyboard_led_mapping.csv`) for easy manual editing. Supports Skip, Save & Finish, and Cancel buttons. Mapped keys are shown with a blue highlight on the canvas after the wizard completes.

## [1.15.0] - 2026-11-21

### Added
- **Keyboard Backlight Off Switch**: Added a toggle switch in the Keyboard Backlight tab to disable/enable the keyboard backlight entirely. When enabled, the off switch overrides all profile settings and stays active until the user disables it.

## [1.14.0] - 2026-11-21

### Added
- **Keyboard Backlight Control**: Added a new keyboard backlight daemon (`dudes-control-center-kbd-backlight-daemon`) and a new tab in the GUI for managing keyboard backlight profiles. Supports zone-based color profiles with a keyboard schematic visualization. Profiles are stored in `profiles.json` alongside fan and CPU profiles.

## [1.13.1] - 2026-11-21

### Fixed
- **Governor failure no longer blocks profile activation**: When activating a CPU profile via the GUI, if the governor set in the profile is not available on the hardware (e.g., schedutil on systems with only performance/powersave), the daemon now logs a warning and continues to apply the per-core frequencies instead of failing the entire profile activation.

## [1.13.0] - 2026-11-21

### Added
- **CPU CLI tool (dudes-control-center-cpu-cli)**: Added a command-line interface for controlling CPU frequency profiles. Supports showing CPU status, listing custom profiles, applying profiles, switching governors (with abbreviation support: perf, sched, pwr), and setting/getting the hard frequency limit.

## [1.12.0] - 2026-11-20

### Added
- **CPU Profiles in system tray menu**: Added a "CPU Profiles" submenu to the system tray context menu, similar to the existing "Fan Profiles" submenu. Allows switching CPU frequency profiles directly from the tray icon.

## [1.11.0] - 2026-11-20

### Added
- **Hard limit fail-safe enforcer**: Added an independent systemd timer + script that enforces the CPU hard frequency limit every 10 seconds via sysfs. This acts as a fail-safe if the daemon or GUI crashes, ensuring the hard limit is always enforced at the system level.

## [1.10.0] - 2026-11-20

### Added
- **Rename Profile button in Curve Editor**: Added a "Rename Profile" button next to the "Delete Profile" button. Opens a dialog pre-filled with the current profile name. Supports names with spaces. Cannot rename the Default profile.

## [1.9.2] - 2026-11-20

### Fixed
- **Real-time sync of core 0 frequency values to all cores**: When "Apply values to all CPU cores" is enabled, typing a value in core 0's min or max frequency field now automatically updates all other core fields in real-time. Switched from `changed` signal to `input` signal on GtkSpinButton to ensure GTK validates the text before syncing.

## [1.9.1] - 2026-11-20

### Fixed
- **Redundant `is_active` marker removed from fan profiles**: the active fan profile is stored once as `active_profile_index`; the per-profile marker could disagree with it.

## [1.9.0] - 2026-11-20

### Added
- **Batch `SAVE_CUSTOM_PROFILE` command**: the CPU daemon saves all per-core frequencies of a profile in one command instead of one command per core, which makes saving a profile much faster.

### Fixed
- **Active profile not persisted**: activating a fan or CPU profile now stores it as the active profile, so it is used again after a restart.
- **Save button stuck**: the Save button no longer stays pressed while a profile is being saved.

## [1.8.9] - 2026-11-20

### Fixed
- **Restructured profiles.json for symmetry**: Moved `active_profile_index` for fan profiles inside the `fan_profiles` section (nested object), matching the `cpu_freq_profiles` structure. Both sections now use `active_profile_index` and `profiles` as inner keys. Backward compatibility ensures old format files are loaded correctly and migrated on first save.

## [1.8.4] - 2026-11-20

### Fixed
- **Governor always saved as schedutil**: The `load_cpu_governors()` function was truncating each line at `(` before extracting the `gov=xxx` string, so the governor parser never found the value and always fell back to the default `schedutil`. Moved the governor extraction before the line truncation.

## [1.8.3] - 2026-11-20

### Fixed
- **Governor not saved when saving CPU custom profile**: The governor field always saved as `schedutil` regardless of selection. Added `SET_PROFILE_GOVERNOR` daemon command and updated the GUI save handler to read the governor from the combo box and send it before persisting the profile.

## [1.8.0] - 2026-11-19

### Added
- **Configurable hard CPU frequency limit**: The hard max frequency safety limit (previously hardcoded at 3.6 GHz) is now configurable via a new setting in the CPU Profiles tab. Includes a warning label about hardware risk. The limit is persisted to `~/.config/dudes-control-center/cpu/hard_limit.conf` and loaded from the daemon on GUI startup.

## [1.7.1] - 2026-11-19

### Fixed
- **Enter key in profile dialogs**: Added Enter key support for creating and renaming profiles in the CPU tab and curve editor. Pressing Enter now triggers the action button instead of requiring a mouse click.
- **Selection changed after renaming CPU profile**: After renaming a profile, the combo box now stays on the renamed profile instead of switching to whichever profile the daemon marked as active.
- **Removed CPU Auto feature**: Removed the Auto toggle switch from the CPU tab since it serves no purpose when using custom frequency profiles.

## [1.7.0] - 2026-11-19

### Added
- **Spaces supported in profile names**: Changed the IPC protocol between the GUI and CPU daemon from space-delimited to pipe-delimited (`|`), allowing profile names to contain spaces without truncation.

## [1.6.13] - 2026-11-19

### Fixed
- **Apply values to all cores not default on new profile creation**: When creating a new CPU frequency profile, the "Apply values to all cores" option is now enabled by default, matching the behavior of loading existing profiles where this option is the default.

## [1.6.10] - 2026-11-19

### Fixed
- **New curve profile not auto-selected after creation**: When creating a new profile in the curve editor, the GUI stayed on the previous profile instead of switching to the newly created one with a cleared curve points list. Root cause: profile name parsing in `refresh_profile_list()` included a leading space (e.g., `' 213'` instead of `'213'`), so the `strcmp` lookup failed. Fixed by skipping the leading space after the bracket marker.

## [1.6.9] - 2026-11-19

### Fixed
- **Logs written to stdout/stderr instead of log files**: All log output (especially from the fan daemon auto-mode loop running every 5 seconds) was going to stdout/stderr (systemd journal) instead of the designated log files. Fixed by removing stderr dual-write from `log_write()` and replacing all direct `fprintf(stderr)/printf` calls in the fan daemon and GUI with `LOG_*` macros. Logs now correctly go to `/var/log/dudes-control-center/` for daemons and `~/.cache/dudes-control-center/logs/` for the GUI.

## [1.6.8] - 2026-11-18

### Fixed
- **CPU profile max frequency truncated to 2147 MHz**: Any max frequency above ~2147 MHz (2,147,483,647 Hz) was stored correctly but read back as a truncated value due to signed 32-bit integer overflow when parsing JSON. Root cause: cJSON `valueint` is `int32_t` (max 2,147,483,647), so values like 2,400,000,000 Hz overflowed. Fixed by using `valuedouble` instead, which can represent these values exactly.

## [1.6.7] - 2026-11-18

### Fixed
- **CPU core frequency grid not populated on tab switch or after delete**: The grid remained empty on first visit to the CPU Profiles tab and after deleting a profile. Root cause: GTK3 lazy-realizes notebook pages, so building the grid during the `switch-page` callback failed silently. Grid population is now deferred via `g_idle_add` until widgets are fully realized.

## [1.6.6] - 2026-11-18

### Fixed
- **CPU core frequency grid not populated on tab switch or after delete**: When switching to the CPU Profiles tab, the per-core frequency grid was empty until the user manually switched profiles. After deleting a profile, the grid was only cleared but not repopulated with the new active profile. The page-switch callback and delete handler now rebuild the grid with the active profile's data.
- **CPU core grid empty on GUI startup**: On fresh GUI launch, the per-core frequency grid remained empty because the first CPU refresh timer (5s interval) hadn't fired yet. Added an immediate STATUS query on CPU daemon connection so core data is available before the user switches tabs.

## [1.6.5] - 2026-11-18

### Fixed
- **CPU profile name comparison failed with stored display names**: The combo box stored display names with markers (`[*] ProfileName` or `     ProfileName`), but duplicate checks and profile lookups compared against raw names. Added `cpu_profile_name_from_display()` helper to strip markers and whitespace before comparison. Also fixed the rename dialog which showed incorrect default text.

## [1.6.4] - 2026-11-18

### Fixed
- **CPU profile editor not loaded after creation**: When creating a new CPU frequency profile, the per-core frequency grid was not populated with the profile's data. The editor now automatically loads the newly created profile's min/max values.

## [1.6.3] - 2026-11-18

### Fixed
- **CPU profile names included metadata**: The profile names in the combo box included daemon metadata like `(gov=schedutil, cores=24, all_cores=0)`. The `load_cpu_custom_profiles()` function now strips the parenthesized metadata before displaying, so only the marker and profile name are shown.

## [1.6.2] - 2026-11-18

### Fixed
- **CPU custom profiles not selected on tab switch**: When switching to the CPU Profiles tab, the active CPU profile was not loaded or selected in the profile list. The `load_cpu_custom_profiles()` function now detects the `[*]` active marker and selects the correct profile.

## [1.6.1] - 2026-11-18

### Fixed
- **CPU custom profiles not loading after fan_profiles rename**: The `cpu_custom_profile_load_json()` function only handled the nested JSON format, but the GUI writes `cpu_freq_profiles` as a flat array. The loader now handles both flat and nested formats to ensure compatibility.

## [1.6.0] - 2026-11-17

### Added
- **Per-core frequency profile management**: Full UI for creating, deleting, and applying per-core min/max frequency profiles on the CPU Profiles tab.
- **Per-core frequency grid**: 3-column grid (Core | Min MHz | Max MHz) with spinners (800–3600 MHz, step 100) for each core.
- **Apply to All Cores checkbox**: Copies first core's min/max values to all cores for quick uniform configuration.
- **Profile creation dialog**: Modal dialog with duplicate-name detection and confirmation message box.
- **Profile deletion with confirmation**: Yes/No dialog before deleting a frequency profile.

## [1.5.1] - 2026-11-17

### Fixed
- **CPU daemon log lines**: commands are logged with their non-empty arguments only (no duplicate or trailing empty ones).
- **Logs tab reorganized**: the log sections stacked on top of each other became sub-tabs (GUI Log, Fan Daemon Log, CPU Daemon Log), which saves vertical space and leaves room for more daemon logs.

## [1.5.0] - 2026-11-17

### Added
- **Per-core frequency live view on Status tab**: Added a 4-column grid display showing real-time frequency values for all 24 CPU cores, updating every 5 seconds alongside other status data.

### Fixed
- **Per-core frequency display empty on Status tab**: Labels were created but not shown. Added `gtk_widget_show()` per label and `gtk_widget_show_all()` on grid.
- **Current Frequency label on CPU tab showed "N/A"**: Reconnected to first core's frequency after per-core parser replaced old single-core parse.

## [1.4.5] - 2026-11-17

### Fixed
- **Current Frequency label on CPU tab showed "N/A"**: The per-core parser replaced the old single-core frequency parse but never populated the `freq_values` label. Now connected to the first core's frequency.

## [1.4.4] - 2026-11-17

### Fixed
- **Per-core frequency display empty on Status tab**: The per-core labels were created but not shown. Added `gtk_widget_show()` for each label and `gtk_widget_show_all()` on the grid after creation. Increased section height and made it expandable.

## [1.4.3] - 2026-11-17

### Fixed
- **CPU auto-switch toggle crash**: The `state-set` signal callback on `GtkSwitch` was missing the `gboolean` parameter, causing a segfault at offset `0x159`. Fixed the callback signature and added proper signal blocking/unblocking to prevent infinite recursion.
- **CPU auto-switch toggle non-functional**: Added connection check before sending commands, proper error handling with switch revert on failure, and sync of switch state with daemon via `parse_cpu_status`.

## [1.4.2] - 2026-11-16

### Added
- **CPU auto-switch toggle**: Added a toggle switch on the CPU tab to enable/disable automatic governor switching based on temperature/load conditions.

### Fixed
- **CPU auto-switch toggle signal handler**: Initial implementation with correct `GtkSwitch` signal callback signature.

## [1.4.1] - 2026-11-16

### Fixed
- **CPU status refresh not updating after first load**: The CPU daemon closed the client connection after every response, so subsequent timer refreshes read from a dead socket. Fixed by wrapping the read/process/write loop in `handle_client()` to keep the connection alive, matching the fan daemon's behavior.

## [1.4.0] - 2026-11-16

### Added
- **CPU Speed/Frequency Control daemon (`dudes-control-center-cpu-daemon`)**: A separate daemon for CPU speed control has been integrated. This is the first step toward a full Control Center architecture with multiple subsystems, each running its own daemon for fault isolation.
  - New daemon binary: `dudes-control-center-cpu-daemon`
  - New systemd service: `dudes-control-center-cpu-daemon.service`
  - Unix socket: `/run/dudes-control-center-cpu.sock`
  - Config directory: `~/.config/dudes-control-center/cpu/`
  - CPU common module (`dudes-control-center-cpu-common.c/.h`) for all CPU control functions
  - Hard safety limit: 3.6 GHz (`HARD_MAX_FREQ_HZ`)
  - Auto-check interval: 5 seconds
  - Supports all governor and frequency commands from the reference project

### Changed
- **Version numbering corrected**: CPU daemon integration is a feature, so the minor version was bumped from 1.3.x to 1.4.0.

## [1.3.1] - 2026-11-16

### Changed
- **Renamed fan components for Control Center architecture**: The existing daemon, CLI, and all references were renamed to include the "fan" sub-component identifier. This prepares the application for adding CPU Speed Control and other subsystems under the same Control Center umbrella.
  - Daemon binary: `dudes-control-center-daemon` → `dudes-control-center-fan-daemon`
  - CLI binary: `dudes-control-center-cli` → `dudes-control-center-fan-cli`
  - Unix socket: `/run/dudes-control-center.sock` → `/run/dudes-control-center-fan.sock`
  - Systemd service: `dudes-control-center-daemon.service` → `dudes-control-center-fan-daemon.service`
  - PID file: `/run/dudes-control-center-daemon.pid` → `/run/dudes-control-center-fan-daemon.pid`
  - All internal constants, error messages, and scripts updated to match
- **Cleaned up legacy build artifacts**: Removed stale `DEBSRC/` and `build-deb/` folders containing old naming conventions.

## [1.3.0] - 2026-11-16

### Added
- **Suspend/wake recovery**: The GUI now properly recovers after the system wakes from suspend. On socket errors, the connection is marked as broken and the GUI auto-reconnects every 2 seconds in the refresh timer callback.

## [1.2.9] - 2026-11-16

### Changed
- **Reversed log display order**: Log entries in the Log tab now display with the newest content at the top instead of the bottom. New log entries are prepended on refresh, and the view auto-scrolls to the top so you always see the latest entries immediately.

### Fixed
- **Log refresh performance bug**: Replaced per-line buffer inserts with a single bulk insert for both GUI and daemon log refreshes. This prevents GTK main loop blocking during frequent log updates, ensuring the status tab and curve editor remain responsive while the log tab is active.
- **Log display read from wrong path**: `load_gui_logs` used `g_get_user_data_dir()` which resolves to `~/.local/share/`, but the log module writes to `~/.cache/`. The log display was reading a stale file from a previous session. Fixed by using the same `~/.cache/dudes-control-center/logs/` path as the log module.
- **Log lines merging together**: Occasionally, two log entries would appear on the same line in the log display. Root cause: the reversed string prepended to the buffer had no trailing newline, so the last line of the new chunk merged with the first line of the existing buffer. Fixed by appending a trailing newline to both GUI and daemon log buffers.

## [1.2.8] - 2026-11-15

### Changed
- **Window position storage migrated to JSON**: Window position and size are now saved to `~/.config/dudes-control-center/config.json` instead of `window.cfg`. This provides a consistent JSON-based configuration format across the application.

## [1.2.7] - 2026-11-15

### Fixed
- **Duplicate daemon instances**: Added PID file protection (`/run/dudes-control-center-daemon.pid`) to prevent multiple daemon instances from running simultaneously. The PID file is cleaned up on both normal shutdown and signal-triggered exit. This was the likely root cause of the manual mode switch flipping back to OFF, as the second daemon could have a different state than the first.

### Added
- **Debug logging for manual mode**: Added detailed logging in `on_manual_mode_switched()`, `refresh_timer_callback()`, and `parse_status()` to trace the state of the manual mode switch during STATUS polls.

## [1.2.6] - 2026-11-15

### Added
- **Profile names with spaces**: Profile names like "Damn Cool" are now fully supported. Previously, the daemon's command parser used space-delimited `sscanf` which truncated names at the first space. Fixed by extracting the profile name from the original command string in the daemon, and using manual string parsing in the GUI for `LIST_PROFILES` responses.

## [1.2.5] - 2026-11-15

### Fixed
- **Crash when creating a new profile with unsaved curve changes**: If curve points were modified and a new profile was created, the unsaved changes dialog would fire during `refresh_profile_list()` while the create-profile dialog was still open, causing a crash from nested modal dialogs. Fixed by handling unsaved changes at the start of `on_create_profile_clicked()` before any dialogs or daemon communication.
- **Unsaved changes dialog not shown when clicking X to close window**: Clicking the window close button (X) would hide the window to the system tray without checking for unsaved curve point changes. The unsaved changes check was only triggered when switching tabs or profiles, not when closing the window. Fixed by adding `check_unsaved_changes()` call in `on_window_delete_event()` before hiding the window.

## [1.2.4] - 2026-11-15

### Fixed
- **Curve editor not clearing after profile creation**: After creating a new profile, the combo box correctly switched to the new profile but the curve editor still showed the old profile's data. Root cause: in `refresh_profile_list()`, the `refreshing_profile_list` guard flag was cleared after the combo box signal was unblocked, causing the `changed` callback to fire while the flag was still set and return early without loading curve points. Fixed by clearing the flag before unblocking the signal, and added an explicit `load_curve_points_for_profile()` call after profile creation as a safety net.

## [1.2.3] - 2026-11-15

### Fixed
- **Unsaved changes dialog triggered after profile creation**: Creating a new profile could trigger the unsaved curve changes dialog when closing the window, even though no curve edits were made. Root cause: the combo box signal was unblocked too early in `refresh_profile_list()`, allowing the `changed` callback to fire after early returns had already cleared the `refreshing_profile_list` guard. Fixed by keeping the signal blocked until the end of the refresh function.

## [1.2.2] - 2026-11-15

### Fixed
- **Tray menu not updated after profile create/delete**: New or deleted profiles only appeared in the tray context menu after a full application restart. Added `update_tray_menu()` calls after profile creation and deletion.
- **New profile not activated automatically**: After creating a profile, the combo box stayed on the old profile. The newly created profile is now automatically activated in the daemon.

## [1.2.1] - 2026-11-15

### Fixed
- **Profiles tab empty on first visit**:
 Fixed a bug where the Profiles tab showed "No profiles available" when navigating to it immediately after a fresh GUI start. Profiles only appeared after switching away and back.
  - Root cause: GTK3 lazy-realizes notebook pages. The `switch-page` signal fires before the new page's widgets are fully realized, causing `refresh_profile_list()` to bail out at the `gtk_widget_get_realized()` check.
  - Fix: Defer profile list refresh using `g_idle_add()` so it runs after GTK has finished realizing the page widgets.
  - Applied to all three entry points: tab switch, tray left-click, and tray "Show Application" menu item.

## [1.2.0] - 2026-11-15

### Changed
- **JSON-based profile storage**: Replaced custom text-based profile format (`.dat`) with JSON (`.json`)
  - Profiles are now stored as human-readable JSON at `~/.config/dudes-control-center/profiles.json`
  - JSON includes version tracking (`"version": "1.0"`) for future migration support
  - Added `libcjson` as a runtime dependency for JSON parsing

## [1.1.1] - 2026-11-15

### Added
- **Runtime log level control for daemon**
  - Daemon socket commands: `SET_LOG_LEVEL <ERROR|WARN|INFO|DEBUG>` and `GET_LOG_LEVEL`
  - CLI subcommands: `--log-level <LEVEL>` and `--log-level-get`
  - Log level changes are audited in the daemon log file
  - Log level can be changed at runtime without restarting the daemon
  - `daemon_send_command()` helper added to common module for reusable socket communication

### Changed
- Made `log_level_to_string()` public in the logging module (was static)


## [1.1.0] - 2026-11-15

### Changed
- **Full project rename**: "Dudes Fan Control" → "Dudes Control Center"
  - All source files renamed from `dudes-fan-control-*` to `dudes-control-center-*`
  - All header guards updated (`DUDES_FAN_*` → `DUDES_CONTROL_CENTER_*`)
  - Systemd service renamed to `dudes-control-center-daemon.service`
  - Desktop entry renamed to `dudes-control-center.desktop`
  - Config directory changed from `~/.config/dudes-fan-control/` to `~/.config/dudes-control-center/`
  - Log directory changed from `/var/log/dudes-fan-control/` to `/var/log/dudes-control-center/`
  - Socket path changed from `/run/dudes-fan-control.sock` to `/run/dudes-control-center.sock`
  - Icon file renamed from `DudesFanControl.png` to `DudesControlCenter.png`
  - Package name changed to `dudes-control-center`
  - All documentation, build system, and scripts updated
  - DEBSRC legacy build structure updated with new naming

## [1.0.0] - 2026-11-14

### Initial Release
- Fan Control daemon with EC (Embedded Controller) communication
- GTK3 GUI application with:
  - Real-time temperature monitoring (CPU & GPU)
  - Fan speed monitoring (RPM & percentage)
  - Manual fan control mode
  - Multiple profile support with custom temperature curves
  - Curve editor with visual graph
  - Profile management (create, delete, switch)
  - Built-in log viewer (GUI & Daemon logs)
  - System tray integration
- CLI tool for basic fan control
- Logging system with rotation (GUI & Daemon)
- Systemd service for daemon auto-start
- Unix socket IPC between GUI and daemon
- Watchdog timer and fail-safe mode in daemon

[Unreleased]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.52.7...HEAD
[1.52.7]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.52.5...v1.52.7
[1.52.6]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.52.5...v1.52.7
[1.52.5]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.52.4...v1.52.5
[1.52.4]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.52.3...v1.52.4
[1.52.3]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.52.2...v1.52.3
[1.52.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.52.1...v1.52.2
[1.52.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.52.0...v1.52.1
[1.52.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.51.3...v1.52.0
[1.51.3]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.51.2...v1.51.3
[1.51.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.51.1...v1.51.2
[1.51.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.51.0...v1.51.1
[1.51.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.50.5...v1.51.0
[1.50.5]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.50.4...v1.50.5
[1.50.4]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.50.3...v1.50.4
[1.50.3]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.50.2...v1.50.3
[1.50.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.50.1...v1.50.2
[1.50.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.50.0...v1.50.1
[1.50.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.49.2...v1.50.0
[1.49.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.49.1...v1.49.2
[1.49.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.49.0...v1.49.1
[1.49.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.48.2...v1.49.0
[1.48.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.48.1...v1.48.2
[1.48.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.48.0...v1.48.1
[1.48.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.47.0...v1.48.0
[1.47.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.46.0...v1.47.0
[1.46.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.45.0...v1.46.0
[1.45.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.44.1...v1.45.0
[1.44.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.44.0...v1.44.1
[1.44.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.43.0...v1.44.0
[1.43.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.42.0...v1.43.0
[1.42.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.41.0...v1.42.0
[1.41.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.40.1...v1.41.0
[1.40.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.40.0...v1.40.1
[1.40.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.39.0...v1.40.0
[1.39.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.38.1...v1.39.0
[1.38.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.38.0...v1.38.1
[1.38.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.37.0...v1.38.0
[1.37.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.36.1...v1.37.0
[1.36.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.36.0...v1.36.1
[1.36.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.35.0...v1.36.0
[1.35.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.34.4...v1.35.0
[1.34.4]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.34.3...v1.34.4
[1.34.3]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.34.2...v1.34.3
[1.34.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.34.1...v1.34.2
[1.34.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.34.0...v1.34.1
[1.34.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.33.0...v1.34.0
[1.33.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.32.1...v1.33.0
[1.32.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.32.0...v1.32.1
[1.32.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.31.0...v1.32.0
[1.31.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.30.0...v1.31.0
[1.30.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.29.1...v1.30.0
[1.29.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.29.0...v1.29.1
[1.29.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.28.0...v1.29.0
[1.28.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.27.0...v1.28.0
[1.27.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.26.0...v1.27.0
[1.26.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.25.0...v1.26.0
[1.25.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.24.4...v1.25.0
[1.24.4]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.24.3...v1.24.4
[1.24.3]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.24.2...v1.24.3
[1.24.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.24.1...v1.24.2
[1.24.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.24.0...v1.24.1
[1.24.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.23.0...v1.24.0
[1.23.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.22.2...v1.23.0
[1.22.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.22.1...v1.22.2
[1.22.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.22.0...v1.22.1
[1.22.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.21.9...v1.22.0
[1.21.9]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.21.8...v1.21.9
[1.21.8]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.21.7...v1.21.8
[1.21.7]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.21.6...v1.21.7
[1.21.6]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.21.5...v1.21.6
[1.21.5]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.21.4...v1.21.5
[1.21.4]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.21.3...v1.21.4
[1.21.3]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.21.2...v1.21.3
[1.21.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.21.1...v1.21.2
[1.21.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.21.0...v1.21.1
[1.21.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.20.4...v1.21.0
[1.20.4]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.20.3...v1.20.4
[1.20.3]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.20.2...v1.20.3
[1.20.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.20.1...v1.20.2
[1.20.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.20.0...v1.20.1
[1.20.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.19.4...v1.20.0
[1.19.4]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.19.3...v1.19.4
[1.19.3]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.19.2...v1.19.3
[1.19.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.19.1...v1.19.2
[1.19.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.19.0...v1.19.1
[1.19.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.18.8...v1.19.0
[1.18.8]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.18.7...v1.18.8
[1.18.7]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.18.6...v1.18.7
[1.18.6]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.18.5...v1.18.6
[1.18.5]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.18.4...v1.18.5
[1.18.4]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.18.3...v1.18.4
[1.18.3]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.18.2...v1.18.3
[1.18.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.18.1...v1.18.2
[1.18.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.18.0...v1.18.1
[1.18.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.17.3...v1.18.0
[1.17.3]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.17.2...v1.17.3
[1.17.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.17.1...v1.17.2
[1.17.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.17.0...v1.17.1
[1.17.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.16.4...v1.17.0
[1.16.4]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.16.3...v1.16.4
[1.16.3]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.16.2...v1.16.3
[1.16.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.16.1...v1.16.2
[1.16.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.16.0...v1.16.1
[1.16.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.15.0...v1.16.0
[1.15.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.13.0...v1.15.0
[1.13.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.12.0...v1.13.0
[1.12.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.11.0...v1.12.0
[1.11.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.10.0...v1.11.0
[1.10.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.9.0...v1.10.0
[1.9.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.8.0...v1.9.0
[1.8.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.7.0...v1.8.0
[1.7.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.6.7...v1.7.0
[1.6.7]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.6.6...v1.6.7
[1.6.6]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.6.5...v1.6.6
[1.6.5]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.6.4...v1.6.5
[1.6.4]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.6.3...v1.6.4
[1.6.3]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.6.2...v1.6.3
[1.6.2]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.6.1...v1.6.2
[1.6.1]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.6.0...v1.6.1
[1.6.0]: https://github.com/dudewayne/Dudes-Control-Center/compare/v1.5.1...v1.6.0
[1.5.1]: https://github.com/dudewayne/Dudes-Control-Center/releases/tag/v1.5.1
