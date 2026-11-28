// Entry point of gomo-cli (TUI layer). The app itself arrives with CLI-06; for now it only
// answers --version.
#include <iostream>
#include <string_view>

#include "core/version.hpp"

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view{argv[1]} == "--version") {
        std::cout << "gomo-cli " << gomo::cli::version() << '\n';
        return 0;
    }
    std::cerr << "usage: gomo-cli --version\n";
    return 2;
}
