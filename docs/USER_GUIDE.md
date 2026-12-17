# User guide

The window has four parts:

- **Top bar**: connection status, *Connect…* / *Disconnect*, and on the right
  *Support* (*Hardware check*, *Save support report…*).
- **Data folder**: where every measurement is saved.
- **Left**: the **CCD**, **Piezo Stage** and **Measure** panels. *Measure*
  switches between **Mapping** and **Time series**.
- **Right**: the **spectrum** with the CCD wavelength range above it.

Messages appear in the bar at the bottom of the window. Errors also open a small window.

## 1. Connect

Press **Connect…**. A small window opens: choose the **piezo stage** type and
its **Port** (MDT693B) or **Serial** numbers (closed-loop KPC101 / BPC303;
*auto* finds them), then press **Connect** in that window. The choice is
remembered, so next time only *Connect* needs to be pressed. The two status labels in the top bar turn green when the CCD and
the stage are connected.

A closed-loop stage is zeroed while it connects (about 5 s, the piezos go to
0 V), then every move is checked against the strain-gauge reading.
For three KPC101 K-Cubes the order is X,Y,Z. If the axes come out swapped, type
the serial numbers in the right order (e.g. `113000001,113000002,113000003`) and connect again.

If only one device connects, fix the other (cable, power, port) and press
**Connect** again: only the missing device is connected, the other is not touched.

## 2. Cool the CCD

Enter the target in **Set temp.** and press **Cooler**. The label at the top of
the CCD panel shows the temperature: yellow while cooling, **green "Stable"**
when the target is reached. Wait for green before measuring.

## 3. Exposure and EM gain

Set **Exposure** in seconds. On an EMCCD an **EM gain** field appears; start
low and increase only as needed. Both can be changed while live view is running.

## 4. CCD wavelength range

Above the spectrum, enter the wavelength range that falls on the CCD:
**Lower**, **Center**, **Upper** (nm), and the **Laser** wavelength.
Changing *Center* shifts both edges; changing an edge moves the center.

**nm / Raman cm⁻¹** switches the spectrum axis between wavelength and Raman
shift. **Background** also draws the stored background (green) on the plot.

## 5. Background

1. Block the laser.
2. Press **Take** in the CCD panel. Tick **Background** above the plot to see it.
3. Unblock the laser.

With **Subtract from spectra** ticked, the background is subtracted from every
spectrum (live, mapping and time series). **Clear** removes it.

## 6. Live view and finding a spot

Press **Live** for continuous spectra; press it again to stop. While live is
running you can move the stage:

- **Go to**: type X, Y, Z (µm) and press *Go to*.
- **XY arrows**: move by *XY step*. Hold an arrow to keep moving.
- **Z + / −**: focus by *Z step*.

The **X / Y / Z** read-outs at the top of the panel show the stage position.
With the MDT693B (open loop) they are titled **Set position**: the controller
has no position sensor, so this is where the stage was sent, not a measurement.

## 7. Data folder

The **Data folder** row under the top bar is where everything is saved
(*Browse…* to choose). Every map gets its own new folder `map_<date>_<time>`
and every time series `series_<date>_<time>` inside it. **Open** opens the
folder of the last measurement.

## 8. Mapping

Choose **Mapping** in the *Measure* panel.

1. Enter **Initial**, **Final** and **Step** for X and Y (µm). The line below
   shows the number of points and the estimated time.
2. **Settle**: waiting time after each stage move before the exposure.
3. Press **Start mapping**. The progress bar and the line below it show the
   current point. **STOP** ends the map at any time; points already measured are kept.

Z stays where you focused it.

## 9. Time series

Spectra taken again and again at one point, e.g. to follow a sample over time.
The stage does not move: focus and choose the point first (Live, Go to).

1. Choose **Time series** in the *Measure* panel.
2. **Spectra**: how many to take. **Interval**: seconds from the start of one
   spectrum to the start of the next; **0** takes them back to back as fast as
   the CCD allows. The line below shows the total time.
3. Press **Start time series**. The line under the progress bar shows the
   spectrum count and, for long intervals, the time to the next one.
   **STOP** ends the series; spectra already taken are kept.

Exposure, EM gain and background subtraction cannot be changed while a series
runs, so all its spectra are comparable. If one spectrum takes longer than the
interval, the spectra run back to back and a warning is shown.

With an open-loop stage (MDT693B) the spot can slowly drift during a long
series (piezo creep, temperature). Wait a little after moving to the point
before starting.

## 10. Data files

Each map folder contains:

- one file per point, named `<X>x-<Y>y.txt` (for example `5.000x-25.000y.txt`),
  with four tab-separated columns: `pixel  wavelength(nm)  Raman shift(cm⁻¹)  counts`;
- `scan_info.txt`: exposure, CCD temperature, wavelength range, laser, grid and Z.

Each time series folder contains:

- `t0001.txt`, `t0002.txt`, … one spectrum each, in the same four-column format;
- `times.csv`: one row per spectrum: `index, file, time` (clock time with
  milliseconds), `elapsed_s` (seconds from the first spectrum) and
  `ccd_temp_c`;
- `series_info.txt`: exposure, EM gain, CCD temperature, wavelength range,
  laser, number of spectra, interval and stage position.

## 11. Disconnect and closing

**Disconnect** turns the cooler off, waits until the CCD is warmer than
−20 °C, then releases the CCD and the stage. Closing the window does the same
before the program exits. Do not unplug or switch off the CCD while it is cold.
*Disconnect now* / *Force quit now* skip the wait and are not recommended.
