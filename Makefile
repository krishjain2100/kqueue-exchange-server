CXX = clang++
CXXFLAGS = -std=c++17 -Wall -Wextra -Isrc/include

BUILD_DIR = build

# Explicitly list server files to avoid linking the client main() functions
SERVER_SRCS = src/source/main.cpp src/source/server.cpp src/source/session.cpp src/source/protocol.cpp src/source/order_book.cpp
SERVER_OBJS = $(patsubst src/source/%.cpp, $(BUILD_DIR)/%.o, $(SERVER_SRCS))

TARGET_SERVER = $(BUILD_DIR)/exchange_server
TARGET_TRADER = $(BUILD_DIR)/trader_client
TARGET_MD = $(BUILD_DIR)/market_data_client

all: $(BUILD_DIR) $(TARGET_SERVER) $(TARGET_TRADER) $(TARGET_MD)

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(TARGET_SERVER): $(SERVER_OBJS)
	@$(CXX) $(CXXFLAGS) -o $@ $^

$(TARGET_TRADER): src/source/trader_client.cpp
	@$(CXX) $(CXXFLAGS) -o $@ $<

$(TARGET_MD): src/source/market_data_client.cpp
	@$(CXX) $(CXXFLAGS) -o $@ $<

$(BUILD_DIR)/%.o: src/source/%.cpp
	@$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	@rm -rf $(BUILD_DIR)

.PHONY: all clean