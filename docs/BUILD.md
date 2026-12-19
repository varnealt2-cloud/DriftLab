# Build and verification

The supplied Windows x64 EXE is the complete app. Everything below is for development. Source and recorded test results are included so the analysis can be audited.

## Build on Windows or Linux

Use Zig 0.13.0 from [ziglang.org](https://ziglang.org/download/) on PATH. Run the commands from the extracted DriftLab directory. On Linux or macOS run `sh build.sh`. Windows Command Prompt equivalents follow.

```bat
zig cc -target x86_64-windows-gnu -O2 -std=c11 -Wall -Wextra -fno-builtin -fno-math-errno -c src/app.c -o DriftLab.obj
zig cc -target x86_64-windows-gnu -nostdlib -Wl,--subsystem,windows -Wl,--entry,entry -s DriftLab.obj -lkernel32 -luser32 -lgdi32 -lhid -lsetupapi -lcomdlg32 -lcfgmgr32 -lshell32 -ladvapi32 -o DriftLab.exe
```

The target is native x64 on Windows 10 22H2 or later. The EXE imports only the nine Windows DLLs listed in TEST-RESULTS.txt. DriftLab needs no separately installed runtime. Raw Accel is optional and external. Its own dependencies apply. Missing system APIs on a stripped Windows image can prevent loading before any message appears. No signing key, driver, service, game integration or network client is included. The EXE is unsigned. PE timestamps can change the hash when rebuilding.

## Reproduce the checks

Run from the project root on Linux. These are development dependencies only. Build the EXE first. Preserve a copy before rebuilding if comparing hashes.

```sh
set -eu
sh build.sh
for t in test test_egg test_model test_rajson; do
  zig cc -std=c11 -O2 -Wall -Wextra src/$t.c -o ./$t -lm
  ./$t
  gcc -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=undefined,address,float-cast-overflow -fno-sanitize-recover=all -no-pie src/$t.c -o ./$t-san -lm
  ASAN_OPTIONS=detect_leaks=0 ./$t-san
done
python -m pip install unicorn==2.1.4 pefile==2024.8.26
python src/test_pe.py
for b in second odd trailing network oversize missing disabled linked; do
  DRIFTLAB_BOOT=$b python src/test_pe.py
done
sha256sum DriftLab.exe
objdump -p DriftLab.exe | grep 'DLL Name'
```

On Windows, compile the four native tests with Zig using .exe output names. The sanitizer pass above is the Linux check. It covers the four native harnesses. The Windows code runs in Unicorn with mocked API calls. No test injects desktop input. The EXE also checks a synthetic slope and arc at startup. The emulator checks specific paths and record counts. The fixture exercises parsing and patch locations. It is synthetic and is not a usable Raw Accel installation or proof that the real writer accepts it.

For the optional layout matrix, supply Microsoft's Segoe UI [normal](https://c.s-microsoft.com/static/fonts/segoe-ui/west-european/normal/latest.woff2) and [semibold](https://c.s-microsoft.com/static/fonts/segoe-ui/west-european/semibold/latest.woff2) as regular.woff2 and semibold.woff2 in a development directory. Font files are not distributed.

```sh
python -m pip install fonttools==4.61.1 Brotli
export DRIFTLAB_FONTS=/path/to/font/directory
for z in 100 125 150 200; do
  for a in 1 0; do
    DRIFTLAB_SCALE=$z DRIFTLAB_ANIM=$a python src/test_pe.py
  done
done
```

The harness reads actual glyph advances, uses a 1.25 em vertical box, checks text rectangles against one another and the logical canvas, and checks the final blit size. The file path uses a separate, bounded DrawTextW rectangle. The logical canvas is fixed at 1024 × 700, so the text fit calculations are identical across scales. The mock varies the destination, DPI, scaled clicks and animation preference. It does not reproduce Windows shaping, hinting, rasterization, font substitution or real monitor moves. Without DRIFTLAB_FONTS, widths are approximate. The optional --svg argument writes drawing previews to the working directory. The screenshots in docs/images were rendered from these previews.

## Measurement

The start screen counts moving reports on the foreground window. A peak over five timer samples is a rough rate estimate. Coalescing, idle reports, scheduling delays, sensor settings and filtering can bias it. Registration requests device notifications and remains foreground-only until teardown. A removal of the tracked mouse or a power interruption resets the run. Capture accepts only relative motion from the selected mouse. The app reads the dispatched record first and then up to 16 buffer batches per dispatch. The native x64 header and mouse payload are each 24 bytes. The 256 KiB buffer uses 8-byte alignment and rounded strides. There is no WOW64 target.

There are 24 passes in six blocks. Each block contains both directions at both speeds. Capture stores up to 65,536 moving reports per pass. Timing uses delivery time, shared within each batch. A gap above 180 ms, a click, wheel, focus loss, second device, read error, overflow or duration over six seconds rejects a swipe. Movement must span 40 ms to 4 s with at least 12 moving reports, 400 to 500,000 net horizontal counts, no more than 6% reversal, 18% maximum horizontal step, absolute slope at most 0.47 and vertical excursion at most 60% of chord length.

After aligning both directions, positions are normalized by the chord length. The integrals XX, XY and YY use piecewise linear segments weighted by absolute horizontal travel. Vertical segments affect subsequent positions and peak. The graph uses 81 display samples and an unchanged horizontal progress axis. Path error is the mean of per-stroke RMS heights as a percent of chord length. The rotation model instead minimizes pooled squared height.

For a measured rotation d the pooled loss is XX sin²(d) + 2 XY sin(d) cos(d) + YY cos²(d). Its minimizing axis is half of atan2(−2 XY, XX − YY). In screen coordinates positive Y points down. A straight rightward swipe sloping down needs a negative turn. The nominal interval centers on the mean of six block fits, with half-width 2.570582 times the sample standard deviation divided by sqrt(6). It concerns the block mean, which may differ from the pooled fit. It assumes roughly independent, similarly distributed block estimates. It cannot account for adaptation, systematic bias or repeated selection.

The first 12 passes fit a trial turn. The last 12 must improve by at least 5% overall and in each direction. The final fit uses all 24. It must agree with an interval excluding zero, have magnitude 0.15° to 30°, at least 18 agreeing endpoints, all four condition means opposing the correction, less than 2° range and a majority steady component in the shape index. The guide condition is excluded. Both decision paths require fast speed over 1.2 times slow speed, at most six retries and a maximum 80 ms gap. A level result additionally requires magnitude below 0.15°, mean bend below 0.5%, direction difference below 0.5°, condition range below 1° and path error below 0.6%. These are engineering thresholds.

The shape index splits normalized endpoint heights (100 sin of chord tilt) into the squared mean, between-direction and within-direction components, each divided by three. Mean squared perpendicular bend is added as a separate term. The first three components exactly partition the straight-chord statistic. The four shares sum to one for a positive index. Real bend and tilt can interact, so the shares do not decompose measured path loss. The whole-degree sweep in the text export is a separate legacy simulation and never drives Apply.

With fixed output ratio q, a further driver rotation d gives predicted height q x sin(d) + y cos(d). The target refits the moments using q² XX, q XY and YY. For a straight path this reduces to atan(tan(phi) / q). The app checks both the first-half mapped turn and the rounded full-fit change on the second half. Only the first check is independent of that half. Absolute targets beyond 45° are blocked. Separate axis acceleration, smoothing, prior snapping, mismatched live settings and quantization can invalidate this approximation. The preview graph is illustrative.

Comparison uses six paired block differences in mean path error. It checks CPI, rate, sensor angle except in Sensor trial, width within 20%, duration within 30%, pace, quality and guide status. Unknown labels can match. Check the physical setup yourself.

## Local storage and recovery

The classic driver file must be below 1 MiB. Recognized settings need the classic profile fields, ratios, snapping, device IDs and disable flags. There are limits of 16 profiles, 32 device entries and 64 levels for skipped containers. Unknown, unrelated parameters are preserved. The writer performs its own validation. Unsupported layouts stop safely. Use a short, fully local path on a fixed drive. Directories and reparse-point files are rejected for critical reads. This does not verify the provenance of an executable or protect against concurrent hostile changes in a writable directory.

The first original is retained. Later pre-change copies use numbered files in DriftLab-data. The application writes a new temporary file, flushes it, checks the current bytes again and replaces the settings file. A writer refusal triggers a checked rollback. An unknown process outcome blocks further writer launches in that instance. Disk, registry and driver changes are separate operations. A crash or external edit between them can require recovery. Check settings and startup after any warning.

The Run value is a quoted writer path and one quoted settings path. Windows limits the command to 260 characters. StartupApproved status is a heuristic. Recheck after restarting. A writer launched directly by Windows reads the file as it exists then. Keep snapping off and avoid swapping files or programs in that folder. DriftLab cannot police later changes by other software.

Recovery files begin with rawaccel-link.txt. The link is UTF-16LE. A .previous file may contain the first replaced link. Numbered .settings- files are earlier settings, .run- files hold prior UTF-16 Run data, .approval- files hold prior binary startup data and .old-script- files hold retired startup scripts. Undo removes DriftLab startup values. It never reinstalls an old script. Keep recovery data private and do not execute it. A same-session named mutex prevents a second normal instance. Saved DL1 summaries use a corruption check and bounds validation, have no authentication and cannot authorize Apply.
