// Host tests for webOS CA bundle selection (bundled IPK store preferred, system fallback).
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

#include "webos/adapters/webos_ca_bundle.hpp"

using namespace xs;

static int g_fail = 0, g_checks = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        g_checks++;                                                              \
        if (!(cond)) {                                                           \
            g_fail++;                                                            \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
        }                                                                        \
    } while (0)

#define CHECK_EQ(a, b)                                                           \
    do {                                                                         \
        g_checks++;                                                              \
        auto _a = (a);                                                           \
        auto _b = (b);                                                           \
        if (!(_a == _b)) {                                                       \
            g_fail++;                                                            \
            fprintf(stderr, "FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); \
        }                                                                        \
    } while (0)

int main() {
    char dir[] = "/tmp/xc-ca-bundle-XXXXXX";
    CHECK(mkdtemp(dir) != nullptr);
    const std::string root(dir);
    const std::string bundled = root + "/bundled-ca.crt";
    const std::string system = root + "/system-ca.crt";
    {
        std::ofstream out(bundled);
        out << "bundled\n";
    }
    {
        std::ofstream out(system);
        out << "system\n";
    }
    // Bundled copy wins when both exist; missing/unreadable entries are skipped.
    CHECK_EQ(webos::select_ca_bundle({root + "/missing.crt", bundled, system}), bundled);
    CHECK_EQ(webos::select_ca_bundle({root + "/missing.crt", system}), system);
    CHECK_EQ(webos::select_ca_bundle({root + "/missing.crt", ""}), std::string());
    CHECK_EQ(webos::select_ca_bundle({}), std::string());
    unlink(bundled.c_str());
    unlink(system.c_str());
    rmdir(dir);
    printf("webos-ca-bundle: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
