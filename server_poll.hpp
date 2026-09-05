#pragma once
#include <vector>
#include <string>
#include <unordered_map>
#include <poll.h>
#include "session.hpp"
#include "order_book.hpp"

class ExchangeServer {
public:
    ExchangeServer(int port);
    void run();

private:
    int server_fd;
    long long next_connection_id = 1;
    std::vector<struct pollfd> fds;
    std::unordered_map<int, size_t> fd_to_index; 
    std::unordered_map<int, std::string> client_buffers;
    std::unordered_map<int, std::string> outbound_buffers; 
    SessionManager session_manager;
    OrderBook order_book;

    void accept_connection();
    void handle_client(int fd_index);
    void handle_buy_sell(Session* session, int client_fd, Command* cmd);
    void disconnect_client(int fd_index);
    bool process_message(int client_fd, const std::string& msg);
    void send_response(int client_fd, const std::string& msg);
    void flush_outbound(int fd_index);
};