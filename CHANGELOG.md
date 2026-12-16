# Changelog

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
