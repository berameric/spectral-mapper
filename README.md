# Spectral Mapper

Raman / photoluminescence **spectral mapping** for an Andor Newton CCD and a
Thorlabs NanoMax piezo stage. The program moves the stage over an X/Y grid,
records one spectrum per point and saves every spectrum as a text file.
It can also take a **time series**: spectra again and again at one point,
back to back or at a set interval. The laser is controlled separately.

It replaces the LabVIEW program `Piezo_ccd_wavelength_yeni stage.vi` and writes
the same file format, so existing analysis tools keep working.

## Download

Get the latest Windows version from **[Releases](../../releases/latest)**
(`SpectralMapper-…-windows-x64.zip`), unzip it and follow the installation guide.

## Guides

| | |
|---|---|
| [Installation](docs/INSTALL.md) | What the PC needs, first start |
| [User guide](docs/USER_GUIDE.md) | Cooling, background, live view, stage, mapping, time series, data files |
| [Troubleshooting](docs/TROUBLESHOOTING.md) | Error messages, Hardware check, sending a support report |
| [Developer guide](docs/DEVELOPER.md) | Building, tests, code layout, making a release |

## Supported hardware

| Device | Driver | Status |
|---|---|---|
| Andor Newton CCD, conventional or EMCCD | [Andor SDK2 / SOLIS](https://andor.oxinst.com/downloads) | supported; EM gain appears automatically on EMCCDs |
| NanoMax 300, open loop, with Thorlabs MDT693B | [Thorlabs MDT693B software](https://www.thorlabs.com/software-pages/mdt69xb?tabName=Software) (if COM port is missing) | supported |
| NanoMax 300, closed loop (strain gauges, e.g. MAX311D), with three Thorlabs KPC101 K-Cubes or one BPC303 | [Thorlabs Kinesis (64-bit)](https://www.thorlabs.com/software-pages/Motion_Control) | supported |

Windows 10/11, 64-bit. See [Installation](docs/INSTALL.md) for driver setup notes.

## Safety built in

- The CCD is never switched off while cold: *Disconnect* and closing the window
  first warm it above −20 °C.
- EM gain is capped (`camera.em_gain_limit`, default 300).
- The piezo is never driven outside its travel or above the controller's
  front-panel voltage limit.
- A lost cable or a switched-off device is detected and reported once, clearly.

## Developed at

Developed by the [LAMDA Research Group](https://nano-optoelectronics.istanbul.edu.tr/en/content/subgroups/lamda)
within the [Nano & Optoelectronics Research Laboratories](https://nano-optoelectronics.istanbul.edu.tr/en/),
Department of Physics, Faculty of Science, Istanbul University.

## Support

Press **Hardware check**, then **Save support report…**, and e-mail the file to
b.berameric@gmail.com. See [Troubleshooting](docs/TROUBLESHOOTING.md).

## License

GPL-3.0 (see [LICENSE](LICENSE)). Includes [QCustomPlot](https://www.qcustomplot.com/) (GPL-3.0).
