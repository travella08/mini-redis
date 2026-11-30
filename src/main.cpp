#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "commands.h"
#include "server.h"
#include "store.h"

namespace {

std::string escape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '\r') out += "\\r";
        else if (c == '\n') out += "\\n";
        else out += c;
    }
    return "\"" + out + "\"";
}

void run_repl() {
    Store store;
    std::string line;

    while (std::cout << "mini-redis> " << std::flush, std::getline(std::cin, line)) {
        std::istringstream words(line);
        std::vector<std::string> args;
        for (std::string w; words >> w;) args.push_back(w);
        if (args.empty()) continue;

        std::cout << escape(execute(store, args)) << "\n";
    }
    std::cout << "\n";
}

void usage(const char* prog) {
    std::cerr << "usage: " << prog << " [port]\n"
              << "       " << prog << " --repl\n";
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--repl") {
        run_repl();
        return 0;
    }

    int port = 6379;
    if (argc > 1) {
        port = std::atoi(argv[1]);
    }
    if (port <= 0 || port > 65535) {
        usage(argv[0]);
        return 1;
    }

    try {
        Server server(static_cast<uint16_t>(port));
        server.run();
    } catch (const std::exception& e) {
        std::cerr << "mini-redis: " << e.what() << "\n";
        return 1;
    }
}
