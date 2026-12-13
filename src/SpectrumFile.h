#pragma once
#include <string>
#include <vector>

// Pixel -> wavelength is linear between the detector edges, which are
// center +/- span/2. This reproduces the legacy LabVIEW output exactly.
struct SpectralAxis {
    std::vector<double> wavelengthNm;
    std::vector<double> ramanCm1;  // 1e7/laser - 1e7/wavelength
};
SpectralAxis makeAxis(int pixels, double centerNm, double spanNm, double laserNm);

// Legacy file name: "<x>x-<y>y.txt" with 3 decimals, e.g. "5.000x-25.000y.txt".
std::string spectrumFileName(double x, double y);

// Legacy format read by the analysis notebooks and mapping_standalone:
// pixel \t wavelength \t raman shift \t intensity, 6 decimals, CRLF, no header.
bool writeSpectrumFile(const std::string& path, const SpectralAxis& axis,
                       const std::vector<double>& intensity);
