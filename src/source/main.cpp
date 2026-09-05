#include "server.hpp"
#include <iostream>
#include <cstdlib>
#include <csignal>

static void handle_shutdown_signal(int) {
    g_shutdown_requested = 1;   // the ONLY thing this function does
}

int main(int argc, char* argv[]) {
    std::cout.setf(std::ios::unitbuf);
    signal(SIGPIPE, SIG_IGN); // Ignore SIGPIPE to prevent crashes when sending to disconnected clients
    // There is another way to ignore SIGPIPE using setsockopt with SO_NOSIGPIPE, but it's not portable across all platforms. 
    // Using signal(SIGPIPE, SIG_IGN) is a more portable solution. 
    // SIG_IGN is a standard way to ignore signals in POSIX-compliant systems, and it works on both Linux and macOS.
    signal(SIGINT, handle_shutdown_signal);   
    signal(SIGTERM, handle_shutdown_signal);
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