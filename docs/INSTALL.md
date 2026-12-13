# Installation (Windows)

Besides Spectral Mapper itself, the PC only needs the **drivers of the devices**.
LabVIEW, NI-VISA, Qt or the Visual C++ redistributable are **not** needed.

## 1. Andor CCD driver

Install the **Andor SDK2** or **Andor SOLIS** (either one installs the CCD driver).
Spectral Mapper uses the file `atmcd64d.dll` from that installation.

If Spectral Mapper later says `atmcd64d.dll not found`, copy `atmcd64d.dll`
from the Andor installation folder (for example `C:\Program Files\Andor SDK\` or
`C:\Program Files\Andor SOLIS\`) into the Spectral Mapper folder, next to
`SpectralMapper.exe`.

## 2. Piezo controller driver

Connect the MDT693B by USB and switch it on. Open **Device Manager →
Ports (COM & LPT)**. If a new COM port appears, nothing else is needed.
If not, install the driver from the Thorlabs MDT693B software package
(thorlabs.com → MDT693B → Software).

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
2. In the top bar choose the piezo stage **Port** (the COM port from step 2;
   press *Refresh* if the list is empty) and press **Connect**.
3. Press **Hardware check**. Every line should show **OK**.
   If not, see [Troubleshooting](TROUBLESHOOTING.md).

## 5. Optional: who receives support reports

Close the program, open `mapping.ini` in the program folder with Notepad and
fill in the line

```
support.contact = name@university.edu
```

The program then shows this address when it asks the user to send a support report.
