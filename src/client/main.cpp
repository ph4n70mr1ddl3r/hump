#include "client.hpp"
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc >= 2 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
        // Explicitly requested help goes to stdout (like the server's --help),
        // not stderr: stderr is for diagnostics, and a caller capturing stdout
        // (e.g. `poker_bot --help`) would otherwise see nothing.
        std::cout << "Usage: " << argv[0] << " [host] [port] [name]" << std::endl;
        return 0;
    }
    std::string host = (argc >= 2) ? argv[1] : "localhost";
    std::string port = (argc >= 3) ? argv[2] : "8080";
    std::string name = (argc >= 4) ? argv[3] : "Bot";

    Client client(host, port, name);
    client.run();
    return 0;
}