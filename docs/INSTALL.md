# Installation (Windows)

Besides Spectral Mapper itself, the PC only needs the **drivers of the devices**.
LabVIEW, NI-VISA, Qt or the Visual C++ redistributable are **not** needed.

## 1. Andor CCD driver

Install the **Andor SDK2** or **Andor SOLIS** (either one installs the CCD driver)
from the [Andor Downloads portal](https://andor.oxinst.com/downloads) (requires an
Oxford Instruments / Andor account, or use the USB media shipped with the camera).
Spectral Mapper uses the file `atmcd64d.dll` from that installation.

If Spectral Mapper later says `atmcd64d.dll not found`, copy `atmcd64d.dll`
from the Andor installation folder (for example `C:\Program Files\Andor SDK\` or
`C:\Program Files\Andor SOLIS\`) into the Spectral Mapper folder, next to
`SpectralMapper.exe`.

## 2. Piezo controller driver

Connect the MDT693B by USB and switch it on. Open **Device Manager →
Ports (COM & LPT)**. If a new COM port appears, nothing else is needed.
If not, install the driver from the [Thorlabs MDT693B software package](https://www.thorlabs.com/software-pages/mdt69xb?tabName=Software)
(thorlabs.com → MDT693B → Software).

### Closed-loop stage (KPC101 or BPC303)

Install **Thorlabs Kinesis (64-bit)** from the
[Thorlabs Motion Control software page](https://www.thorlabs.com/software-pages/Motion_Control)
(thorlabs.com → Software → Kinesis; choose **Kinesis 64-Bit Software for Windows**,
not XA).
It installs the controller drivers and the files Spectral Mapper uses.

- Connect the strain-gauge (feedback) cables between the stage and the controller(s).
- **Close the Kinesis program** before starting Spectral Mapper: only one
  program can use the controllers.
- KPC101: note which K-Cube drives which axis (X, Y, Z). The serial number is
  on each K-Cube's label.

## 3. Spectral Mapper

1. Download `SpectralMapper-…-windows-x64.zip` from the
   [Releases](../../../releases/latest) page.
2. Unzip it to a folder **you can write to**, for example `C:\SpectralMapper`
   or the Desktop. Do **not** use `C:\Program Files`: the program keeps its
   settings (`mapping.ini`) and log (`mapping_log.txt`) in its own folder.
3. Start `SpectralMapper.exe`. Windows may ask whether to run an app from an
   unknown publisher: choose *More info → Run anyway*.

## 4. First start

1. **Close Andor SOLIS** if it is open (only one program can use the CCD).
2. Press **Setup…** (top right) and choose the **piezo stage** type:
   - *MDT693B (open loop)*: choose the **Port** (the COM port from step 2;
     press *Refresh* if the list is empty).
   - *KPC101 x3 (closed loop)*: leave **Serials X,Y,Z** on *auto*, or choose /
     type the three serial numbers in the order X,Y,Z.
   - *BPC303 (closed loop)*: leave **Serial** on *auto* or choose it.

   Close the Setup window and press **Connect**. A closed-loop stage is zeroed when it connects (about
   5 s; the piezos briefly go to 0 V).
3. Choose **Support → Hardware check**. Every line should show **OK**.
   If not, see [Troubleshooting](TROUBLESHOOTING.md).

## 5. Support

Problems that cannot be solved with the [Troubleshooting](TROUBLESHOOTING.md)
guide: choose **Support → Hardware check**, then **Save support report…**, and e-mail the
file to **b.berameric@gmail.com**.

(The address shown by the program is the `support.contact` line in `mapping.ini`.)
