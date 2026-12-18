#include "order_book.hpp"
#include <algorithm>
#include <climits>
#include <iterator>

Order* OrderBook::add_order(int client_fd, long long owner_connection_id, bool is_buy, const std::string& instrument, int qty, int price) {
    if (next_order_id > INT_MAX) return nullptr;
    int id = static_cast<int>(next_order_id++);
    Order new_order{id, client_fd, owner_connection_id, is_buy, instrument, qty, price};
    auto& book = is_buy ? buy_orders : sell_orders;
    book[instrument][price].push_back(new_order);
    auto it = std::prev(book[instrument][price].end());
    order_locations[id] = it;
    return &(*it);
}

void OrderBook::erase_order(OrderIt it, int order_id) {
    auto& book = it->is_buy ? buy_orders : sell_orders;
    auto instr_it = book.find(it->instrument);
    if (instr_it != book.end()) {
        auto price_it = instr_it->second.find(it->price);
        if (price_it != instr_it->second.end()) {
            price_it->second.erase(it);
            if (price_it->second.empty()) instr_it->second.erase(price_it);  
            if (instr_it->second.empty()) book.erase(instr_it);   
        }
    }
    order_locations.erase(order_id);
}

std::string OrderBook::cancel_order(Session* session, int order_id) {
    if (!session || session->role != ClientRole::TRADER) { return "ERROR Only traders can cancel orders"; }
    if (order_id >= next_order_id) { return "ERROR Invalid order ID"; }
    auto loc_it = order_locations.find(order_id);
    if (loc_it == order_locations.end()) { return "ERROR Order is no longer open"; }
    OrderIt it = loc_it->second;
    if (it->owner_fd != session->fd || it->owner_connection_id != session->connection_id) { return "ERROR Cannot cancel another trader's order"; }
    erase_order(it, order_id);
    return "ORDER_CANCELLED " + std::to_string(order_id);
}

std::vector<Trade> OrderBook::match_orders(Order* new_order) {
    std::vector<Trade> executed_trades;
    auto& opposite = new_order->is_buy ? sell_orders : buy_orders;
    while (new_order->quantity > 0) {
        // erase_order() may delete this price level, so look it up every time
        auto instr_it = opposite.find(new_order->instrument);
        if (instr_it == opposite.end()) break;
        auto price_it = instr_it->second.find(new_order->price);
        if (price_it == instr_it->second.end()) break;
        auto& resting = price_it->second.front();
        int trade_qty = std::min(new_order->quantity, resting.quantity);
        if (new_order->is_buy) {
            executed_trades.push_back({
                new_order->owner_fd, resting.owner_fd,
                new_order->owner_connection_id, resting.owner_connection_id,
                new_order->instrument, trade_qty, new_order->price
            });
        } else {
            executed_trades.push_back({
                resting.owner_fd, new_order->owner_fd,
                resting.owner_connection_id, new_order->owner_connection_id,
                new_order->instrument, trade_qty, new_order->price
            });
        }
        new_order->quantity -= trade_qty;
        resting.quantity -= trade_qty;
        if (resting.quantity == 0) {
            auto it = order_locations.find(resting.order_id);
            if (it != order_locations.end()) erase_order(it->second, resting.order_id);
        }
    }
    if (new_order->quantity == 0) {
        auto it = order_locations.find(new_order->order_id);
        if (it != order_locations.end()) erase_order(it->second, new_order->order_id);
    }
    return executed_trades;
}
