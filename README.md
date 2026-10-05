# TCP Trading System

A multi-client electronic trading system in C++11, built directly on POSIX TCP sockets with no networking libraries. Traders log in from separate terminals, place limit orders on ten items, and a central server matches them by price-time priority.

## Features

- **Matching engine** with a separate buy and sell queue per item, partial fills, and fills across several price levels
- **Concurrent clients**, one server thread per connection
- **Per-item locking**, so orders for different items don't block each other
- **Binary wire protocol** with fixed-layout packed structs
- **Login and sessions**: three attempts per connection, and one active session per trader
- **Live views** of the best bid and offer for every item, and of each trader's own recent trades

## Project structure

```
.
├── src/
│   ├── server.cpp      Connections, login, sessions, request routing
│   ├── client.cpp      Interactive terminal client
│   ├── matching.cpp    Matching engine, order queues and trade history
│   ├── matching.h      Matching engine interface
│   └── protocol.h      Message structs, send_all() and recv_all()
├── data/
│   ├── traders.txt     Demo trader accounts (read by the server)
│   └── items.txt       Item codes and names (read by the client)
├── Makefile
└── README.md
```

## Getting started

You need `g++` (or Clang) with C++11 support and `make`, on macOS, Linux or WSL.

```bash
make
```

Run both programs from the project root, because they read their files from `data/`.

```bash
# Terminal 1: the server
./bin/server 8080

# Terminals 2, 3, ...: one client per trader
./bin/client 127.0.0.1 8080
```

Log in with any account from `data/traders.txt`, such as `alice` / `pass_alice` or `bob` / `pass_bob`.

## Example

Bob places two sell orders for Gold (item 5): 5 units at $50 and 5 units at $60. Alice then bids for 15 units at up to $70:

```
Enter Item code (1-10): 5
Enter quantity to buy: 15
Enter max price willing to pay: 70
>> Partially matched 10 unit(s); 5 unit(s) added to buy queue.
```

Alice gets the cheapest units first, each at the seller's price. Her trade history shows both fills, and the 5 unfilled units stay in the book as a bid at $70:

```
Type  | Item (Code/Name) | Qty | Price  | Counterparty
------------------------------------------------------------
BUY  | 5 (Gold)         |   5 | $   50 | Trader 2
BUY  | 5 (Gold)         |   5 | $   60 | Trader 2
```

## How it works

```
client ──┐
client ──┼── TCP ──> server: one thread per client ──> matching engine
client ──┘                                              ├─ item 1:  buy/sell queues + mutex
                                                        ├─ ...
                                                        ├─ item 10: buy/sell queues + mutex
                                                        └─ trade history + mutex
```

### Matching

Each item has a buy queue sorted from highest price to lowest, and a sell queue sorted from lowest to highest. Orders at the same price stay in arrival order, which gives price-time priority.

An incoming order trades against the front of the opposite queue while the prices cross, always at the resting order's price. Anything left over joins its own queue. Each fill at the front of the queue is O(1), and inserting a resting order is O(n) in the length of the queue.

### Concurrency

Every item has its own mutex, so a Wheat order and a Gold order can be matched at the same time. A separate mutex protects the shared trade history.

### Wire protocol

Every message starts with a 4-byte `int32` type, which tells the receiver how many more bytes to read.

| Type | Message | Direction | Size (bytes) |
|-----:|---------|-----------|-------------:|
| 1 | Login request | client → server | 68 |
| 2 | Login response | server → client | 76 |
| 3 / 4 | Buy / sell order | client → server | 20 |
| 5 | Order acknowledgement | server → client | 136 |
| 6 | Order book request | client → server | 8 |
| 7 | Order book response | server → client | 180 |
| 8 | Trade history request | client → server | 8 |
| 9 | Trade history response | server → client | 1008 |
| 10 | Logout request | client → server | 4 |
| 11 | Logout acknowledgement | server → client | 4 |

- **Partial reads and writes:** TCP is a byte stream, so one `recv()` may return only part of a message. `send_all()` and `recv_all()` loop until the full message has been transferred.
- **Struct layout:** the structs are packed with `#pragma pack(push, 1)`, so compiler padding can't change their size.
- **Trader identity:** the server uses the trader from the logged-in session and ignores the ID sent with an order, so one client can't trade as another.

### Design choices

- Prices and quantities are integers, which avoids floating-point rounding.
- Both the client and the server check that the item code is 1-10 and that the quantity and price are positive.
- `SIGPIPE` is ignored, so a client that disconnects mid-reply can't bring the server down.

## Limitations

- The order book and trade history live in memory and are lost when the server stops.
- Passwords are stored and sent in plain text. The accounts in `data/traders.txt` are for demo use only.
- Integers are sent in host byte order, so both machines must have the same endianness.
- A trader's own buy and sell orders can match each other.
- Trade history returns a trader's 50 most recent trades.
