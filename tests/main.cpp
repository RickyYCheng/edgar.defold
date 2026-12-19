// SPDX-License-Identifier: MIT
#include "test.h"

int main(int argc, char** argv) {
    int count = 0, failed = 0;
    for (const auto& c : test::Case::all()) {
        if (argc > 1 && std::string(c.name).find(argv[1]) == std::string::npos)
            continue;
        ++count;
        try {
            c.run();
        } catch (const std::exception& e) {
            std::cerr << "FAIL " << c.name << "  " << e.what() << '\n';
            ++failed;
        }
    }
    std::cout << count << " cases, " << test::checks << " checks, " << failed << " failures\n";
    return (failed || !count) ? 1 : 0;
}
