#pragma once
#include <vector>
#include <string>
#include <unordered_map>
#include <sys/event.h> 
#include <csignal> 
#include "session.hpp"
#include "order_book.hpp"

extern volatile sig_atomic_t g_shutdown_requested;

class ExchangeServer {
public:
    ExchangeServer(const std::string& host, int port);
    void run();
    void shutdown_server(); 

private:
    int server_fd;
    int kq;
    long long next_connection_id = 1;
    std::unordered_map<int, std::string> client_buffers;
    std::unordered_map<int, std::string> outbound_buffers; 
    SessionManager session_manager;
    OrderBook order_book;

    void accept_connection();
    void handle_client(int client_fd);
    void handle_buy_sell(Session* session, int client_fd, Command* cmd);
    void disconnect_client(int client_fd);
    bool process_message(int client_fd, const std::string& msg);
    void send_response(int client_fd, const std::string& msg);
    void flush_outbound(int fd_index);
    void watch_write(int client_fd, bool enable);   
    void set_nonblocking(int fd);
};