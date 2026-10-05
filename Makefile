CXX      = g++
CXXFLAGS = -Wall -Wextra -std=c++11 -pthread -g

SRC = src
BIN = bin

all: $(BIN)/server $(BIN)/client

$(BIN)/server: $(SRC)/server.cpp $(SRC)/matching.cpp $(SRC)/matching.h $(SRC)/protocol.h | $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC)/server.cpp $(SRC)/matching.cpp

$(BIN)/client: $(SRC)/client.cpp $(SRC)/protocol.h | $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC)/client.cpp

$(BIN):
	mkdir -p $(BIN)

clean:
	rm -rf $(BIN)

.PHONY: all clean
