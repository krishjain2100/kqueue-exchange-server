#include "server.hpp"
#include <iostream>
#include <cstdlib>
#include <csignal>

int main(int argc, char* argv[]) {
    signal(SIGPIPE, SIG_IGN); // Ignore SIGPIPE to prevent crashes when sending to disconnected clients
    // There is another way to ignore SIGPIPE using setsockopt with SO_NOSIGPIPE, but it's not portable across all platforms. 
    // Using signal(SIGPIPE, SIG_IGN) is a more portable solution.
    int port = 8888; 
    if (argc > 2) {
        port = std::atoi(argv[2]); // Handles ./run-server <ip> <port>
    }
    std::cout << "Starting Exchange Server...\n";
    ExchangeServer server(port);
    try {
        server.run();
    } catch (const std::exception& e) { // Catch order ID overflow
        std::cerr << "[Error] Exception: " << e.what() << "\n";
    }
    return 0;
}