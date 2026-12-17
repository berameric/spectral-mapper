# Troubleshooting

## Step 1: Hardware check

Choose **Support → Hardware check** (top right). It connects what is not connected and
tests both devices step by step:

| Step | What it does |
|---|---|
| CCD connection | opens the CCD, reads model, size, EM amplifier |
| CCD temperature | reads the sensor temperature |
| CCD test frame | takes one 0.1 s spectrum; warns if all pixels are equal (shutter closed / no signal) or saturated |
| Piezo stage connection | opens the controller on the chosen port |
| Piezo stage position | reads X, Y, Z |
| Piezo stage move test | moves X by 0.5 µm and back, checks the position read back |

Each line shows **OK**, **WARN** or **FAIL** with the reason.

## Step 2: Common messages

| Message | What to do |
|---|---|
| `atmcd64d.dll not found` | Install the Andor SDK or SOLIS, or copy `atmcd64d.dll` next to `SpectralMapper.exe` ([Installation](INSTALL.md)). |
| `Initialize failed …` | Switch the CCD on, close Andor SOLIS, check the USB cable, press Connect. |
| `No answer from an MDT693B on COMx` | Switch the controller on; choose the right port (press *Refresh*); check the USB cable. |
| `Cannot open COMx` | The port does not exist or another program uses it. Check Device Manager; close other programs. |
| `Thorlabs.MotionControl…dll not found` | Install Thorlabs Kinesis (64-bit) ([Installation](INSTALL.md)). |
| `… found only in Program Files (x86) (32-bit Kinesis)` | Uninstall or replace with the **64-bit** version of Thorlabs Kinesis ([Installation](INSTALL.md)). |
| `Kinesis could not list devices` / `Cannot open KPC101 / BPC303 …` | Close the Kinesis program, check USB cables and power, press Connect. |
| `Found 1 KPC101 K-Cube(s); need one per axis` | A K-Cube is not connected or not powered. |
| `No strain gauge reading on …` | The stage's feedback cable is not connected to that controller channel. |
| `… did not reach … um` | Closed-loop move failed: check the feedback cable; run Hardware check. |
| `MDT693B front-panel voltage limit … is below …` | The limit switch is set lower than `stage.volts_at_full_travel`; only part of the travel is usable. Set the switch higher (75 V for a NanoMax 300). |
| `MDT693B X output reads … V but … V was set` | The front-panel knob was turned or the controller did not take a command. The read-out now follows the real output; check that the controller is in remote mode. |
| MDT693B (open loop): positions not repeatable | Open loop has no position sensor; hysteresis and creep move the stage by up to ~10 % of a move. The program approaches every point from below (`stage.approach_um`, default 2) and waits longer after long moves (`stage.long_move_settle_ms`, default 1000) in `mapping.ini`. Raise *Settle* if the first points of each row look shifted. A NanoMax with strain gauges on a KPC101 / BPC303 removes the problem. |
| X and Y (or Z) swapped | KPC101: type the serial numbers in the order X,Y,Z in the *Serials* field. |
| `Lost connection to the CCD / piezo controller` | A cable came out or a device was switched off. Fix it and press Connect. |
| `Map stopped at point k of N …` | The map was interrupted. The k measured points are already saved in the folder shown. |
| `Cannot write …` | The data folder is full or read-only. Choose another folder with *Browse…*. |
| Temperature never turns green | The target may be too low for the cooling (air/water). Try a higher *Set temp.*. |
| Spectrum is flat | Shutter closed, laser blocked, or the spectrometer is not set to the range in *Lower/Upper*. |

## Step 3: Support report

If the problem cannot be fixed on site:

1. Choose **Support → Hardware check** (so the report contains the device details).
2. Press **Save support report…** in the result window, or choose
   **Support → Save support report…**. The file `SpectralMapper-report-<date>.txt` is saved on the Desktop.
3. E-mail this file to **b.berameric@gmail.com** (the program shows this
   address too) with a short description of what happened.

The report is a plain text file. It contains the program and Windows version,
the hardware check results, CCD details (model, serial number, SDK version,
readout speeds, temperature range), the last commands exchanged with the piezo
controller, the serial ports, the settings (`mapping.ini`) and the end of the
log file. It contains no spectra and no personal data beyond what is in the settings.
