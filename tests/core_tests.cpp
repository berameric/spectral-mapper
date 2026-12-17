// Checks that the new program writes spectra exactly like the LabVIEW program,
// so the existing analysis notebooks and mapping_standalone keep working.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "Controller.h"
#include "Settings.h"
#include "SpectrumFile.h"

static int failures = 0;
#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                \
        }                                                              \
    } while (0)

static bool near(double a, double b, double tol) { return std::fabs(a - b) < tol; }

int main() {
    // Values from a real LabVIEW file (5.000x-25.000y.txt, 1024 px, 532 nm laser):
    // first row 533.913389 nm / 67.362897 cm-1, last row 556.021777 nm.
    SpectralAxis ax = makeAxis(1024, 544.967583, 22.108388, 532.0);
    CHECK(near(ax.wavelengthNm.front(), 533.913389, 1e-5));
    CHECK(near(ax.wavelengthNm.back(), 556.021777, 1e-5));
    CHECK(near(ax.wavelengthNm[1] - ax.wavelengthNm[0], 0.021611, 1e-6));
    CHECK(near(ax.ramanCm1.front(), 67.362897, 1e-3));
    CHECK(near(ax.ramanCm1[1023], 812.085401, 1e-2));

    CHECK(spectrumFileName(5, 25) == "5.000x-25.000y.txt");
    CHECK(spectrumFileName(0.5, 12.25) == "0.500x-12.250y.txt");

    std::vector<double> counts(1024, 13.0);
    const char* path = "core_tests_spectrum.txt";
    CHECK(writeSpectrumFile(path, ax, counts));
    std::ifstream in(path, std::ios::binary);
    std::string first;
    std::getline(in, first);
    // Same layout as LabVIEW: 4 tab-separated fields, 6 decimals, CRLF.
    double px, wl, rs, I;
    char tail[8] = {};
    CHECK(std::sscanf(first.c_str(), "%lf\t%lf\t%lf\t%lf%1s", &px, &wl, &rs, &I, tail) == 4);
    CHECK(first.back() == '\r');
    CHECK(first.find("0.000000\t533.9133") == 0);
    CHECK(near(rs, 67.3629, 1e-3) && I == 13.0);
    CHECK(first.size() == std::string("0.000000\t533.913389\t67.362908\t13.000000\r").size());
    std::remove(path);

    Settings a;
    a.cameraBackend = "andor";
    a.laserNm = 785.0;
    a.outputDir = "C:\\Data\\maps";
    CHECK(a.save("core_tests.ini"));
    Settings b;
    CHECK(b.load("core_tests.ini"));
    CHECK(b.cameraBackend == "andor" && b.laserNm == 785.0 && b.outputDir == "C:\\Data\\maps");
    std::remove("core_tests.ini");

    // An empty support.contact in an old mapping.ini falls back to the maintainer.
    {
        std::ofstream("core_tests_empty.ini") << "support.contact = \n";
        Settings c;
        c.load("core_tests_empty.ini");
        CHECK(c.supportContact == Settings::kDefaultSupportContact);
        std::remove("core_tests_empty.ini");
    }

    // A grid that ends at the end of the travel never steps past it by rounding.
    for (int a = 0; a < 200; ++a)
        for (int st = 1; st <= 50; ++st) {
            std::vector<double> g = gridAxis(a / 10.0, 20.0, st / 10.0);
            CHECK(g.front() == a / 10.0 && g.back() <= 20.0);
        }
    CHECK(gridAxis(0.3, 20, 0.1).size() == 198 && gridAxis(0.3, 20, 0.1).back() == 20.0);

    std::printf(failures ? "%d test(s) failed\n" : "all tests passed\n", failures);
    return failures ? 1 : 0;
}
