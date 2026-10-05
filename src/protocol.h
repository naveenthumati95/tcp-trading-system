#ifndef PROTOCOL_H
#define PROTOCOL_H

/*
 * protocol.h
 *
 * This file defines the communication protocol between the client and the
 * server. Instead of sending raw strings, we send these structs over the socket
 * using send() and recv(). This ensures both sides know exactly how many bytes
 * to read and what the data means.
 */

#include <cstdint>
#include <sys/types.h>
#include <sys/socket.h>

/*
 * send_all: keeps calling send() until all 'len' bytes from 'buf' have been
 * written to socket 'fd', or an error occurs.
 * Returns total bytes sent on success, -1 on error.
 */
static inline ssize_t send_all(int fd, const void* buf, size_t len) {
    const char* ptr = static_cast<const char*>(buf);
    size_t remaining = len;
    while (remaining > 0) {
        ssize_t sent = send(fd, ptr, remaining, 0);
        if (sent <= 0) return -1;
        ptr       += sent;
        remaining -= static_cast<size_t>(sent);
    }
    return static_cast<ssize_t>(len);
}

/*
 * recv_all: keeps calling recv() until all 'len' bytes have been read into
 * 'buf', or an error/EOF occurs.
 * Returns total bytes received on success, 0 on clean EOF, -1 on error.
 */
static inline ssize_t recv_all(int fd, void* buf, size_t len) {
    char* ptr = static_cast<char*>(buf);
    size_t remaining = len;
    while (remaining > 0) {
        ssize_t got = recv(fd, ptr, remaining, 0);
        if (got == 0)  return 0;
        if (got < 0)   return -1;
        ptr       += got;
        remaining -= static_cast<size_t>(got);
    }
    return static_cast<ssize_t>(len);
}

// Define message types so the receiver knows how to cast the incoming data
#define MSG_LOGIN 1
#define MSG_LOGIN_ACK 2
#define MSG_BUY_ORDER 3
#define MSG_SELL_ORDER 4
#define MSG_ORDER_ACK 5
#define VIEW_ORDER_REQUEST 6
#define VIEW_ORDER_RESPONSE 7
#define VIEW_TRADE_REQUEST 8
#define VIEW_TRADE_RESPONSE 9
#define MSG_LOGOUT_REQUEST 10
#define MSG_LOGOUT_ACK 11

// Message structures mapped to the network packet payloads.
// These guarantee cross-platform compatibility and exact byte sizing.
#pragma pack(push, 1)

struct LoginRequest {
    int32_t type;
    char trader_id[32]; // String ID (e.g. "alice")
    char pass[32];
};

struct LoginResponse {
    int32_t type;
    int32_t status;
    int32_t trader_code; // Assigned integer code (1-5)
    char message[64];
};

struct OrderRequest {
    int32_t type;
    int32_t trader_id;
    int32_t item_code;
    int32_t qty;
    int32_t amount;
};

struct OrderACK {
    int32_t type;
    int32_t status;
    char message[128];
};

// Helper struct to hold the status of 1 item
struct ItemStatus {
    int32_t best_buy_price;
    int32_t best_buy_qty;
    int32_t best_sell_price;
    int32_t best_sell_qty;
};

struct OrderStatusRequest {
    int32_t type;
    int32_t trader_id;
};

struct OrderStatusResponse {
    int32_t type;
    ItemStatus items[11];  // 1 to 10 reps
};

// Helper struct for single trade
struct TradeRecord {
    int32_t buyer_id;
    int32_t seller_id;
    int32_t item_code;
    int32_t qty;
    int32_t price;
};

struct TradeStatusRequest {
    int32_t type;
    int32_t trader_id;
};

struct TradeStatusResponse {
    int32_t type;
    int32_t num_trades;
    TradeRecord trades[50];  // Holds up to 50 recent trades
};

#pragma pack(pop)

#endif
