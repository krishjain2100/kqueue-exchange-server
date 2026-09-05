#pragma once
#include <string>

enum class ClientRole { UNKNOWN, TRADER, MARKET_DATA };
enum class CmdType { LOGIN, BUY, SELL, CANCEL, SUBSCRIBE, UNSUBSCRIBE, QUIT };
struct Command {
    CmdType type;
    std::string username = "";
    std::string instrument = "";
    int id = -1;
    int quantity = -1;
    int price = -1;     
    std::string status = "";     
};

Command parse_command(const std::string& raw_msg);