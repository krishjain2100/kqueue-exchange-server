#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <list>
#include "session.hpp"

struct Order {
    int order_id;
    int owner_fd;
    long long owner_connection_id;
    bool is_buy;
    std::string instrument;
    int quantity;
    int price;
};

struct Trade {
    int buyer_fd;
    int seller_fd;
    long long buyer_connection_id;
    long long seller_connection_id;
    std::string instrument;
    int quantity;
    int price;
};

class OrderBook {
public:
    // nullptr if we run out of order IDs
    Order* add_order(int client_fd, long long owner_connection_id, bool is_buy, const std::string& instrument, int qty, int price);
    using OrderIt = std::list<Order>::iterator;
    void erase_order(OrderIt it, int order_id);
    std::string cancel_order(Session* session, int order_id);
    std::vector<Trade> match_orders(Order* new_order);

private:
    long long next_order_id = 0;
    std::unordered_map<std::string, std::unordered_map<int, std::list<Order>>> buy_orders;
    std::unordered_map<std::string, std::unordered_map<int, std::list<Order>>> sell_orders;
    std::unordered_map<int, OrderIt> order_locations;
};
