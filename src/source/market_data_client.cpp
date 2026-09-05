#include <iostream>
#include <string>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <poll.h>

int main(int argc, char* argv[]) {
    if (argc < 3) { std::cerr << "Usage: " << argv[0] << " <IP> <PORT> [INSTRUMENT]\n"; return 1;}
    std::string ip = argv[1];
    int port = std::stoi(argv[2]);
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return 1;
    struct sockaddr_in serv_addr;
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &serv_addr.sin_addr) <= 0) return 1;
    if (connect(sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) return 1;
    if (argc >= 4) {
        std::string sub_msg = "SUBSCRIBE " + std::string(argv[3]) + "\n";
        send(sock, sub_msg.c_str(), sub_msg.length(), 0);
    }
    struct pollfd fds[2];
    fds[0].fd = STDIN_FILENO;
    fds[0].events = POLLIN;
    fds[1].fd = sock;
    fds[1].events = POLLIN;
    bool shutting_down = false;
    char buffer[4096];
    while (true) {
        if (poll(fds, 2, -1) < 0) break;
        if (fds[1].revents & POLLIN) {  // Handle incoming asynchronous notifications from the server
            int bytes_read = recv(sock, buffer, sizeof(buffer) - 1, 0);
            if (bytes_read <= 0) { std::cout << "\n[Server disconnected]\n"; break; }
            buffer[bytes_read] = '\0';
            std::cout << buffer;
            std::cout.flush();
        }
        if (!shutting_down && (fds[0].revents & POLLIN)) { // Handle manual user input from the terminal
            int bytes_read = read(STDIN_FILENO, buffer, sizeof(buffer) - 1);
            if (bytes_read <= 0) break;
            send(sock, buffer, bytes_read, 0);
            buffer[bytes_read] = '\0';
            std::string input(buffer);
            if (input.find("QUIT") == 0) {
                shutting_down = true;
                fds[0].events = 0;
                shutdown(sock, SHUT_WR);
            }
        }
    }
    close(sock);
    return 0;
}