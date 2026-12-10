# CronusEmu

Xbox 360 plugin that runs Cronus Zen `.gpc` scripts on the console itself, with no Cronus
device. It compiles the script source on the console and applies it to the controller input of
whatever game is running.

Drop your Zen Studio scripts in a folder, press a button combo in game, and they run, without
changing a single line.

## Features

- Runs plain `.gpc` scripts straight from Zen Studio, no edits needed
- Works in any game, not just COD
- Up to 10 scripts, switched in game with one button combo
- Skips empty slots, so with 2 scripts it cycles off → 1 → 2 → off
- Unloads automatically when you go back to the dashboard
- On-screen notification for every load, unload and script error
- Accepts Xbox 360, Xbox One, PS3, PS4, PS5, Switch and Wii button names
- Saves `set_pvar` values per script, like the Zen does

## Requirements

- RGH or JTAG Xbox 360
- A Brain

## Install

1. Download `CronusEmu.xex` from the release.
2. Copy it to the console, for example `Hdd:\Plugins\CronusEmu.xex`.
3. Add it to `launch.ini` in a free plugin slot:
   ```ini
   plugin3 = Hdd:\Plugins\CronusEmu.xex
   ```
4. Reboot. A few seconds after the dashboard loads you'll see
   **"CronusEmu loaded - L3+R3+RB in game"**.

The `Hdd:\Cronus` folder is created on first boot.

## Using it

1. Put scripts in `Hdd:\Cronus\` named `1.gpc` to `10.gpc`.
   Save them from Zen Studio as plain `.gpc` source. Compiled `.bin` files are not supported.
2. In any game press **L3 + R3 + RB** (click both sticks and hold the right bumper). Each press
   loads the next script that exists: off -> 1 -> 2 ... -> 10 -> off. A notification shows
   which one loaded.
3. Going back to the dashboard (official, Aurora or Freestyle) unloads the script.
   The hotkey does nothing there.

The script runs on the controller that pressed the hotkey.

If a script has an error, the notification shows the line and `Hdd:\Cronus\log.txt` has the
details. The log also lists every Zen-only function a script uses that is ignored here.

## What's supported

| Area | Supported |
| --- | --- |
| Structure | `main`, `init`, `combo`, `function`, `define`, `const`, `enum`, `data`, `remap`, `unmap` |
| Variables | `int` variables, 1D and 2D arrays, `const` arrays, 32-bit math |
| Flow | `if` / `else`, `while`, `do`, `for`, `break`, `continue`, `return`, `? :` |
| Input | `get_val`, `set_val`, `get_lval`, `get_ival`, `get_ptime`, `event_press`, `event_release`, `swap`, `block`, `sensitivity`, `deadzone`, `stickize`, `set_polar`, `get_polar` |
| Combos | `combo_run`, `combo_running`, `combo_stop`, `combo_restart`, `combo_suspend` / `combo_resume` (and `_all`), `combo_current_step`, `combo_step_time_left`, `wait`, `call` |
| Math | `abs`, `inv`, `pow`, `isqrt`, `random`, `min`, `max`, `clamp`, `set_bit`, `clear_bit`, `test_bit`, `set_bits`, `get_bits` |
| Device | `get_pvar` / `set_pvar`, `get_rtime`, `get_slot`, `load_slot`, `vm_tctrl` |

Semicolons are optional, the same as in Zen Studio.

## Not supported

- Zen hardware: OLED screen, LEDs, rumble, PS4 touchpad and motion, keyboard and mouse,
  adaptive triggers. Scripts that use these still load; those lines just do nothing.
- Buttons a 360 pad doesn't have (paddles and so on) always read as 0.
- Compiled `.bin` scripts.

## Timing

Games only read the controller once per frame, so a press shorter than one frame (about 17 ms at
60 fps, 33 ms at 30 fps) can be missed. Most trickshot scripts are fine; if a combo is
inconsistent, make its shortest `wait()` at least 40 ms.

## Troubleshooting

| Problem | Fix |
| --- | --- |
| No "CronusEmu loaded" notification | Check the path in `launch.ini`. If another plugin uses base address `0x91A40000`, change `baseaddr` in `xex.xml` and rebuild. |
| "input hook failed" | Another plugin may be hooking controller input. Try loading CronusEmu on its own. |
| Script won't load | Read `Hdd:\Cronus\log.txt` for the line and the error. |
| Combo works on a Zen but not here | Raise short `wait()` values to 40 ms or more (see Timing). |

## Building from source

Visual Studio 2010 with the Xbox 360 SDK. Open `CronusEmu.vcxproj` and build
`Release | Xbox 360`. The output is `bin\CronusEmu.xex`.

`test\harness.cpp` builds with any C++ compiler together with `src\gpc.cpp` and prints what a
script outputs for simulated button presses, so you can test scripts on a PC.

## Credits

- Detour hooking class by iMoD1998
- Cronus Zen and Zen Studio belong to Collective Minds. This project is not affiliated with
  or endorsed by them.

## Disclaimer

Made for offline play, system link and private servers. Don't use it to cheat in online
matches against other people.
