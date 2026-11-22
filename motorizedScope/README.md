# Motorized panorama head: Canon M50 BLE proof of concept

The sketch combines both existing TMC2209/FastAccelStepper axes with
[Canon BLE remote](https://github.com/maxmacstn/ESP32-Canon-BLE-Remote),
which emulates a Canon BR-E1. Its author lists the EOS M50 / EOS Kiss M
as tested. The old Pixel volume-key keyboard emulation has been replaced.
Motor pins, currents, movement settings, snake traversal and dry-run controls
are unchanged.

## Build

Use the original ESP32 target (ESP32 Dev Module, `esp32:esp32:esp32`).
The pinout uses two hardware UARTs in addition to the console and is not a
generic ESP32-C3/S3 configuration.

The verification uses these versions:

| Component | Version |
| --- | --- |
| Arduino CLI | 1.3.1 |
| Espressif Arduino ESP32 core | 2.0.17 |
| FastAccelStepper | 2.0.0 |
| TMCStepper | 0.7.3 |
| Canon BLE remote | 1.0.2 |
| ArduinoNvs | tag `2.10`, commit `26f53d080838a7f10bb14d557f101bb8f53944c2` |

These dependencies are installed in the existing Arduino environment.
The repository ignores its `libraries` directory. For a fresh installation,
install the pinned ESP32 core and motor libraries through Boards/Library
Manager. Install Canon BLE remote 1.0.2 and ArduinoNvs separately, because
the latter is missing from this environment's Library Manager index.

With `arduino-cli` on PATH and configured to use your sketchbook:

```powershell
arduino-cli lib install 'FastAccelStepper@2.0.0' 'TMCStepper@0.7.3'
arduino-cli lib install 'Canon BLE remote@1.0.2' --no-deps
$previousUnsafeInstall = $env:ARDUINO_LIBRARY_ENABLE_UNSAFE_INSTALL
try {
    $env:ARDUINO_LIBRARY_ENABLE_UNSAFE_INSTALL = 'true'
    arduino-cli lib install --git-url 'https://github.com/rpolitex/ArduinoNvs.git#2.10'
} finally {
    $env:ARDUINO_LIBRARY_ENABLE_UNSAFE_INSTALL = $previousUnsafeInstall
}
```

Compile from this folder:

```powershell
.\build.ps1
```

The script finds the Arduino IDE's bundled CLI if it is not on PATH and
uses the IDE's CLI configuration when present. `-ArduinoCli`, `-ConfigFile`,
`-Board` and `-BuildPath` can override those choices. It only compiles,
and saves build artifacts outside the sketch by default. It does not upload.
ESP32 core 3.x compatibility is not established by this check.

## Verified build result (2026-11-14)

The combined firmware compiled and linked successfully with the versions
above, using the default partition scheme for `esp32:esp32:esp32`:

- Program storage: **1,168,569 / 1,310,720 bytes (89%)**.
- Static/global RAM: **44,772 / 327,680 bytes**, with 282,908 bytes reported
  available for local variables. Runtime BLE heap/stack usage is additional
  and has not been measured on hardware.
- Two upstream `-Wnarrowing` warnings in Canon BLE remote 1.0.2 (`trigger`
  and `focus` byte masks). No compile/link errors. Dependencies were not patched.
- `git diff --check` passed.

The successful build log is at `C:\projects\motorizedScope-build\canon-build.log`.
The image fits without selecting a larger application partition. Run the
build helper to generate fresh binaries before any hardware test.

## Movement with PuTTY

Manual directional movement now uses arrow keys. The old `l/r/u/d` and `L/R/U/D` bindings
are removed and those letters are available for future commands.

| Keys | Distance | Current AZ / EL microsteps | Speed |
| --- | --- | --- | --- |
| Arrow | One frame pitch | 2,800 / 1,000 | SLOW_SPEED |
| Shift + Arrow | Large movement (currently 10 frame pitches) | 28,000 / 10,000 | FAST_SPEED |
| Ctrl + Arrow | One fifth of a frame pitch | 560 / 200 | SLOW_SPEED |

Up/down move elevation, right/left move azimuth. Micro distances round down
to whole microsteps, with a minimum of one. Holding a key repeats moves.
All three sizes require `e` and are rejected during an active scan. `s` stops
as before. `?` shows the bindings, sizes and required PuTTY keyboard setting.

In **PuTTY > Terminal > Keyboard**, select **xterm-style bitmap** for modified
arrow keys, then save your session. This setting is required to distinguish
Shift and Ctrl. The default **Ctrl toggles app mode** makes Shift indistinguishable
from a plain arrow and makes Ctrl switch between normal/application sequences,
which both represent normal movement in this firmware.
[PuTTY modifier settings](https://the.earth.li/~sgtatham/putty/0.85/htmldoc/Chapter4.html#config-shiftarrow).

Also use **Terminal > Local line editing > Force off** for immediate keypresses
without Enter, and **Local echo > Force off** to avoid showing control characters.
Normal and Application initial cursor-key modes are both supported.

The decoder accepts `ESC [ A-D` and `ESC O A-D` for plain arrows, and
`ESC [ 1;2 A-D` / `ESC [ 1;5 A-D` for Shift/Ctrl (no spaces in the byte stream).
`ESC [ 1;1 A-D` is also a plain arrow. Alt and combined modifiers such as
Ctrl+Shift are deliberately ignored, along with unsupported function keys and
malformed sequences. Parsing is incremental and does not block the main loop.
A 250 ms gap invalidates the sequence; its tail is consumed. After an incomplete
sequence, a normal key may be consumed as its tail; `s` always works, and a new
arrow sequence starts fresh.

`tests/serial_keys_test.cpp` exercises the decoder on a host C++ compiler
(no motors or serial port needed). From a Visual Studio Developer PowerShell,
run these commands in the sketch folder to keep test artifacts outside it:

```powershell
cl /EHsc /W4 /WX /Fe:"$env:TEMP\scope-keys.exe" /Fo:"$env:TEMP\scope-keys.obj" tests\serial_keys_test.cpp
& "$env:TEMP\scope-keys.exe"
```

Modifier validation (2026-11-20): decoder and actual-sketch host tests passed,
including all twelve direction/size combinations, their speeds, removed letter
bindings and power/scan interlocks. ESP32 compile/link also passed.
Program storage: 1,171,189 / 1,310,720 bytes (89%). Static/global RAM:
44,788 / 327,680 bytes. Build log: `C:\projects\motorizedScope-build\modifier-build.log`.
Binaries: `C:\projects\motorizedScope-build\modifier-firmware`.
No firmware was uploaded during this check.

## Motor power: e / x

Motors start **de-energized**. Press `e` to energize both axes before using
movement keys, arrows, home return, setting corners or starting a scan.
Power stays on between moves and throughout a panorama, including exposures.

- `e`: energize both motors. Pressing it again preserves the current home/target.
- `s`: cancel the scan and decelerate, retaining the current power state.
- `x`: de-energize both motors once stopped and with no active scan. If busy,
  send `s`, wait for the motors to finish stopping, then send `x` again.
- `p`: show motor power and whether home is defined. Counts shown without a
  defined home are unreferenced, and cannot track manual cable movements.

While de-energized, movement commands are rejected instead of silently turning
the motors back on. Camera pairing, `f`, status and help remain available.
Releasing power clears home and the target corner because manual movement can
change the physical position. After manual adjustment, press `e`, then set
the top-left with `c` and the bottom-right with `b` before scanning again.

The telescope may shift when holding torque is removed, depending on balance
and mount gearing. Support it when first trying `x`. Disabling motor current
does not mechanically disconnect the motor or gears from the slow-motion cables.

The motor-power regression test includes the actual sketch and replaces only
its hardware/library interfaces with fakes. It covers all arrow sizes, directions
and speeds, removed letter bindings, boot state, all movement
and corner gates, stop/deceleration, every scan phase, output failures, a full
dry scan, and the pairing recovery help. Run it from Developer PowerShell:

```powershell
cl /EHsc /W4 /WX /Itests\fakes /Fe:"$env:TEMP\scope-power.exe" /Fo:"$env:TEMP\scope-power.obj" tests\motor_power_test.cpp
& "$env:TEMP\scope-power.exe"
```

Motor-power validation (2026-11-20): both host regression suites and the
ESP32 compile/link passed. Program storage: 1,171,013 / 1,310,720 bytes (89%).
Static/global RAM: 44,780 / 327,680 bytes. Only the two known upstream Canon
byte-mask warnings were reported. Build log:
`C:\projects\motorizedScope-build\motor-power-build.log`.
Binaries: `C:\projects\motorizedScope-build\motor-power-firmware`.
No firmware was uploaded; physical holding/release remains a hardware check.

## Pairing and use

1. On the M50, select **Wireless Communication Settings > Bluetooth Function
   > Remote > Pairing**. This is remote-control pairing, not smartphone pairing.
2. Open the ESP32 serial console at **115200 baud** and send `t` while both
   motors are stationary. Complete any camera pairing prompt.
3. Select the camera's **Self-timer:10s/Remote** drive mode for still photos.
   The library sends the immediate-release command. Use still-photo mode
   when making a panorama, since in movie mode it can toggle recording.
4. Send `f` to test a photo. The camera address is stored in NVS, so ordinary
   restarts should not need another `t`. The remote connects on shutter demand.
5. Press `e` to energize the motors. Use `c`, movement keys and `b` to define the corners, then `g`
   to scan. `y` toggles a dry run that needs no camera. `s` stops/cancels.
   `p` prints status, `?` prints all controls, and `!` prints a compact camera pairing/setup guide.

Pairing is limited to one attempt per ESP32 boot because upstream 1.0.2 keeps
its discovery state between calls. Restart the ESP32 before retrying pairing.
If the camera remembers an old pairing and cannot pair again, use
**Wireless communication settings > Bluetooth function > Check/clear connection
info > SET > OK**. Then select **Remote > Pairing**, restart the ESP32 and send
`t` once. This cleared the reported pairing problem on this setup, and these
steps are also in the `!` help. If still failing, turn the camera off and
remove/reinsert its battery before another attempt. Normally a saved pairing
is reused by `f`; it does not need another `t` each time.

When a shutter attempt fails, the scan stays at the same frame, waits five
seconds, settles again and retries. A disconnected status before the first
shot is normal. Manual photos and pairing are rejected during movement or
an active scan. Bluetooth operations in this PoC are synchronous: serial
commands, including `s`, wait for an ongoing pairing/connect/trigger call to
return. Those calls are only made with the motors stationary.

## Scope of verification

Compilation/linking verifies that the camera BLE implementation and both
motor-controller libraries can coexist in this firmware image. It does not
verify radio pairing, actual exposures, motor timing under Bluetooth load,
or long-panorama reliability. No firmware has been flashed as part of this
build check.

The upstream library sends shutter writes without a camera capture
acknowledgement. Counters represent commands sent, not confirmed image files.
A dropped connection around a write can therefore make the capture outcome
uncertain. Test pairing, manual photos, a dry run, a small real grid and
camera-disconnect/reconnect behavior before a long panorama. Set exposure,
`SETTLE_MS` and `AFTER_SHOT_MS` so movement cannot begin before exposure and
camera processing finish. A telescope without electronic lens contacts may
also require the camera's release-without-lens option.
