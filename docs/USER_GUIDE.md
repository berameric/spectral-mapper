# User guide

The window has three parts:

- **Top bar**: piezo stage type and port, *Connect* / *Disconnect*,
  connection status, *Hardware check*, *Save report*.
- **Left**: the **CCD**, **Piezo Stage** and **Mapping** panels.
- **Right**: the **spectrum** (large) with the CCD wavelength range above it,
  and the stored **background** below it.

Messages appear in the bar at the bottom of the window. Errors also open a small window.

## 1. Connect

Choose the **piezo stage** type and its **Port** (MDT693B) or **Serial**
numbers (closed-loop KPC101 / BPC303; *auto* finds them), then press
**Connect**. The two status labels in the top bar turn green when the CCD and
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

**Show** switches the spectrum axis between *Wavelength (nm)* and
*Raman shift (cm⁻¹)*.

## 5. Background

1. Block the laser.
2. Press **Take** in the CCD panel. The background appears in the lower plot.
3. Unblock the laser.

With **Subtract from spectra** ticked, the background is subtracted from every
spectrum (live and mapping). **Clear** removes it.

## 6. Live view and finding a spot

Press **Live** for continuous spectra; press it again to stop. While live is
running you can move the stage:

- **Go to**: type X, Y, Z (µm) and press *Go to*.
- **XY arrows**: move by *XY step*. Hold an arrow to keep moving.
- **Z + / −**: focus by *Z step*.

The **X / Y / Z** read-outs at the top of the panel show the stage position.

## 7. Mapping

1. Enter **Initial**, **Final** and **Step** for X and Y (µm). The line below
   shows the number of points and the estimated time.
2. **Settle**: waiting time after each stage move before the exposure.
3. **Save to**: the data folder (*Browse…* to choose). Every map gets its own
   new folder `map_<date>_<time>` inside it.
4. Press **Start mapping**. The progress bar and the line below it show the
   current point. **STOP** ends the map at any time; points already measured are kept.

Z stays where you focused it.

## 8. Data files

Each map folder contains:

- one file per point, named `<X>x-<Y>y.txt` (for example `5.000x-25.000y.txt`),
  with four tab-separated columns: `pixel  wavelength(nm)  Raman shift(cm⁻¹)  counts`;
- `scan_info.txt`: exposure, CCD temperature, wavelength range, laser, grid and Z.

**Open** (Mapping panel) opens the folder of the last map.

## 9. Disconnect and closing

**Disconnect** turns the cooler off, waits until the CCD is warmer than
−20 °C, then releases the CCD and the stage. Closing the window does the same
before the program exits. Do not unplug or switch off the CCD while it is cold.
*Disconnect now* / *Force quit now* skip the wait and are not recommended.
