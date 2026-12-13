#include "SpectrumFile.h"

#include <cstdio>

SpectralAxis makeAxis(int pixels, double centerNm, double spanNm, double laserNm) {
    SpectralAxis a;
    a.wavelengthNm.resize(pixels);
    a.ramanCm1.resize(pixels);
    const double lower = centerNm - spanNm / 2.0;
    const double step = pixels > 1 ? spanNm / (pixels - 1) : 0.0;
    for (int i = 0; i < pixels; ++i) {
        a.wavelengthNm[i] = lower + step * i;
        a.ramanCm1[i] = 1e7 / laserNm - 1e7 / a.wavelengthNm[i];
    }
    return a;
}

std::string spectrumFileName(double x, double y) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.3fx-%.3fy.txt", x, y);
    return buf;
}

bool writeSpectrumFile(const std::string& path, const SpectralAxis& axis,
                       const std::vector<double>& intensity) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    for (size_t i = 0; i < intensity.size(); ++i)
        std::fprintf(f, "%.6f\t%.6f\t%.6f\t%.6f\r\n", double(i), axis.wavelengthNm[i],
                     axis.ramanCm1[i], intensity[i]);
    return std::fclose(f) == 0;
}
