# Changelog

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
