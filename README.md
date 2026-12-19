# DriftLab

You swipe your mouse straight sideways, but the crosshair slides up or down.
DriftLab measures that drift from raw mouse input and tells you what it is: a
steady tilt, a curve, a difference between left and right swipes, or just
inconsistency. If it is a steady tilt, DriftLab can correct it with a fixed
rotation in [Raw Accel](https://github.com/RawAccelOfficial/rawaccel). It never
uses angle snapping.

It works with any mouse. Windows 10 and 11, x64.

![Start screen](docs/images/start.png)

## How it works

1. **Test.** Mark two spots a hand apart on your mousepad and do 24 guided
   swipes. Hold Space during each swipe. It takes about three minutes.
2. **Result.** DriftLab fits the rotation that best levels your swipes. It
   checks that rotation on swipes it did not use for the fit, in both
   directions, and gives a confidence interval. It only offers a fix when the
   tilt is clear and steady.
3. **Fix.** It writes the rotation into Raw Accel's `settings.json`, loads it
   with Raw Accel's `writer.exe`, and adds a sign-in entry so the fix comes
   back after a restart. Your original file is kept as a backup.
4. **Check.** Run the test again to confirm the swipe is level.

| Result | Fix | Check |
| --- | --- | --- |
| ![Result](docs/images/result.png) | ![Fix](docs/images/fix.png) | ![Check](docs/images/check.png) |

Curves, left/right mismatches and inconsistent swipes come from your hand,
grip or setup. No fixed setting can correct them. DriftLab says so instead
of applying a change.

## Mouse detection

DriftLab reads the mouse name and USB ID from Windows and measures the polling
rate while you move. On wired Endgame Gear OP1 8K, OP1 8K v2, XM2 8K, XM2 8K v2
and EL1 it also reads the stored polling rate, DPI and sensor angle. It uses
the protocol documented by
[OpenMouse](https://github.com/OpenMouse-Project/mouse-protocol) and sends
only two read requests.

## What it never does

- Write anything to the mouse.
- Turn angle snapping on. Apply turns Raw Accel's snapping off.
- Inject input, hook other programs or touch any game.
- Install a driver or a service of its own.
- Connect to the internet. The one exception is opening Raw Accel's download
  page when you click it.

Every change can be undone from the app. Undo restores your original Raw
Accel settings with snapping off, loads them, and removes the sign-in entry.

## Download and use

1. Download
   [DriftLab-windows-x64.zip](https://github.com/varnealt2-cloud/DriftLab/raw/main/download/DriftLab-windows-x64.zip)
   and extract it to a short local folder, not OneDrive.
2. Install [Raw Accel](https://github.com/RawAccelOfficial/rawaccel/releases)
   if you want to apply a fix. Use the classic release. DriftLab does not edit
   the GUI 2.0 settings format.
3. Close games and mouse software, then open `DriftLab.exe`. No install or
   admin rights are needed.

[docs/START-HERE.txt](docs/START-HERE.txt) is the one-page version.
[docs/DriftLab-Guide.txt](docs/DriftLab-Guide.txt) explains results,
recovery and the first-run checklist.

Runs are saved as CSV files in `DriftLab-data` next to the app.

SHA-256 of `DriftLab.exe` in the zip:
`8c799615adf1765c410cf70ef21492ea07edd004f9628f7508326717dc7a2e95`

## Status

All automated tests pass: native C tests with sanitizers, and the compiled exe
running in an x64 emulator with mocked Windows APIs. It has not yet been
checked on real hardware with a real Raw Accel install. Please open an issue
with what you see.

Whether a game's anti-cheat accepts Raw Accel is up to that game. DriftLab
itself only reads input and edits Raw Accel's settings file.

## Build from source

Plain C, built with [Zig](https://ziglang.org/download/) 0.13.0, no
dependencies beyond core Windows DLLs.

```sh
sh build.sh
```

That produces `DriftLab.exe`. Windows commands and all test steps are in
[docs/BUILD.md](docs/BUILD.md). The math, thresholds and sources are in
[docs/BUILD.md](docs/BUILD.md) and [docs/RESEARCH.md](docs/RESEARCH.md).

| File | Contents |
| --- | --- |
| `src/analysis.h` | Measurement and rotation model |
| `src/app.c` | Window, input capture and flow |
| `src/ui.h` | Interface drawing |
| `src/detect.h`, `src/egg.h` | Mouse detection, Endgame Gear protocol |
| `src/rawaccel.h`, `src/rajson.h` | Raw Accel settings, backup and sign-in entry |
| `src/test*.c`, `src/test_pe.py` | Native tests and emulator tests |

## License

AGPL-3.0, because DriftLab includes a port of part of OpenMouse
(AGPL-3.0). Raw Accel is MIT and is not included. See [NOTICE.md](NOTICE.md).
