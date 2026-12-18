CXX = clang++
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Isrc/include
DEPFLAGS = -MMD -MP

BUILD_DIR = build

SERVER_SRCS = src/source/main.cpp src/source/server.cpp src/source/session.cpp src/source/protocol.cpp src/source/order_book.cpp
# poll() version
POLL_OBJS = $(BUILD_DIR)/main_poll.o $(BUILD_DIR)/server_poll.o $(BUILD_DIR)/session.o $(BUILD_DIR)/protocol.o $(BUILD_DIR)/order_book.o
CLIENT_OBJS = $(BUILD_DIR)/client_common.o
SERVER_OBJS = $(patsubst src/source/%.cpp, $(BUILD_DIR)/%.o, $(SERVER_SRCS))

TARGET_SERVER = $(BUILD_DIR)/exchange_server
TARGET_POLL = $(BUILD_DIR)/exchange_server_poll
TARGET_TRADER = $(BUILD_DIR)/trader_client
TARGET_MD = $(BUILD_DIR)/market_data_client

all: $(TARGET_SERVER) $(TARGET_POLL) $(TARGET_TRADER) $(TARGET_MD)

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(TARGET_SERVER): $(SERVER_OBJS)
	@$(CXX) $(CXXFLAGS) -o $@ $^

$(TARGET_POLL): $(POLL_OBJS)
	@$(CXX) $(CXXFLAGS) -o $@ $^

$(TARGET_TRADER): $(BUILD_DIR)/trader_client.o $(CLIENT_OBJS)
	@$(CXX) $(CXXFLAGS) -o $@ $^

$(TARGET_MD): $(BUILD_DIR)/market_data_client.o $(CLIENT_OBJS)
	@$(CXX) $(CXXFLAGS) -o $@ $^

$(BUILD_DIR)/%.o: src/source/%.cpp | $(BUILD_DIR)
	@$(CXX) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/main_poll.o: src/source/main.cpp | $(BUILD_DIR)
	@$(CXX) $(CXXFLAGS) -DUSE_POLL $(DEPFLAGS) -c $< -o $@

-include $(wildcard $(BUILD_DIR)/*.d)

clean:
	@rm -rf $(BUILD_DIR)

.PHONY: all clean
