#include "server.hpp"
#include <iostream>
#include <cstdlib>
#include <csignal>

int main(int argc, char* argv[]) {
    signal(SIGPIPE, SIG_IGN); // Ignore SIGPIPE to prevent crashes when sending to disconnected clients
    // There is another way to ignore SIGPIPE using setsockopt with SO_NOSIGPIPE, but it's not portable across all platforms. 
    // Using signal(SIGPIPE, SIG_IGN) is a more portable solution. 
    if (argc < 3) {
        std::cerr << "Usage: " << argv[0] << " <host> <port>\n";
        return 1;
    }
    std::string host = argv[1];
    int port = std::atoi(argv[2]);
    std::cout << "Starting Exchange Server...\n";
    ExchangeServer server(host, port);
    try {
        server.run();
    } catch (const std::exception& e) { // Catch order ID overflow
        std::cerr << "[Error] Exception: " << e.what() << "\n";
    }
    return 0;
}