# Changelog

## 0.2.5

- **Time series**: spectra at one point, a set number of them, back to back or
  one every *Interval* seconds. Saved as `t0001.txt` … in the usual format,
  with `times.csv` (clock time, elapsed seconds, CCD temperature per spectrum)
  and `series_info.txt`. Stop keeps what was measured. Needs only the CCD.
- Simpler window: *Connect…* opens a small window with the stage type and
  port, the hardware check and support report moved to the *Support* menu. The data folder has its own
  row under the top bar and is shared by mapping and time series. The
  background is drawn on the spectrum plot when *Background* is ticked,
  instead of in a second plot.
- The piezo position read-out says *Set position · open loop, not measured*
  for the MDT693B.
- MDT693B (open loop): more repeatable positions. Every target is approached
  from below (`stage.approach_um`) to cancel piezo hysteresis, and long moves
  such as the jump back to the start of a row wait `stage.long_move_settle_ms`
  longer for creep.
- MDT693B: the position read-out shows the commanded position instead of the
  noisy measured voltage, so jog steps no longer accumulate read-back errors.
  If the output really changed (front-panel knob), the read-out follows it and
  a warning is logged.
- MDT693B: a front-panel voltage limit below the full-travel voltage now
  shortens the usable travel with a warning instead of silently clipping moves.
- MDT693B: stale serial input is dropped before each command, so a late reply
  can no longer be taken as the answer to the next query.
- Scans ending at the edge of the travel (e.g. 0.3 to 20 µm, step 0.1) no
  longer fail with a rounding error.
- The *Settle* time set in the window now applies to the next scan without
  reconnecting the stage.

## 0.2.4

- Disconnect and close immediately without showing a CCD warmup dialog or
  waiting for warmup.
- Fix crash when closing the error dialog or closing the application; catch
  driver exceptions during device release and shutdown.

## 0.2.3

- Fix manual stage moves (Go to, Jog, Z focus) failing with `Stopped by user`
  after stopping live view, stopping a scan, or disconnecting/reconnecting.

## 0.2.2

- Add Spectral Mapper application icon (Windows `.exe` and window/taskbar icon).
- Fix Thorlabs MDT693B and Kinesis software download links in `README.md` and `docs/INSTALL.md`.
- Add LAMDA Research Group / Istanbul University affiliation to `README.md`.

## 0.2.1

- Automatically search standard Andor install folders (`Andor SDK`, `Andor SOLIS`,
  `Andor Driver Pack 2`) and `camera.andor_sdk_dir` when loading `atmcd64d.dll`
  on Windows.
- Detect 32-bit Thorlabs Kinesis (`Program Files (x86)`) and report a clear
  error asking for the 64-bit Kinesis installation.
- Add official driver download links to `README.md` and `docs/INSTALL.md`.

## 0.2.0

- Closed-loop NanoMax 300 (strain gauges, e.g. MAX311D) through Thorlabs Kinesis:
  three KPC101 K-Cubes (X,Y,Z) or one BPC303. Serial numbers found
  automatically or entered in the top bar; strain gauges zeroed on connect;
  every move checked against the measured position.
- Support reports name b.berameric@gmail.com as the contact.

## 0.1.0

First version, replacing the LabVIEW program `Piezo_ccd_wavelength_yeni stage.vi`.

- Andor Newton CCD (conventional and EMCCD): cooling, exposure, EM gain,
  background, live view.
- Thorlabs MDT693B piezo controller: go to, XY jog, Z focus, live position read-out.
- X/Y mapping with the LabVIEW file format; STOP keeps the measured points.
- Spectrum in wavelength or Raman shift; stored background shown separately.
- Safe disconnect and exit (CCD warmed above −20 °C first).
- Lost connections detected and reported once.
- Hardware check and support report for remote diagnosis.
