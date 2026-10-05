#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <thread>
#include <csignal>
#include <set>
#include <mutex>
#include <sstream>

#include "matching.h"
#include "protocol.h"

struct TraderCred {
    std::string password;
    int trader_code;
};
std::map<std::string, TraderCred> pass_map;
std::set<int> active_traders;
std::mutex active_traders_lock;

std::set<int> active_sockets;
std::mutex active_sockets_lock;

/*
 * server.cpp
 *
 * This is the main server executable. It sets up the listening socket,
 * accepts incoming client connections, and spawns a thread for each client.
 */

int global_server_fd = -1;

void handle_sigint(int sig) {
    (void)sig;
    printf("\n[Server] Caught SIGINT (Ctrl+C). Shutting down gracefully...\n");
    if (global_server_fd != -1) {
        close(global_server_fd);
    }
    
    std::lock_guard<std::mutex> lock(active_sockets_lock);
    for (int sock : active_sockets) {
        close(sock);
    }
    
    exit(0);
}

// Function that runs in a new thread for every connected client
void client_handler(int client_socket) {
    // Register socket
    {
        std::lock_guard<std::mutex> lock(active_sockets_lock);
        active_sockets.insert(client_socket);
    }

    // Authenticate client connection and validate credentials.
    bool status = false;
    int trader_id = 0;
    std::string string_id;
    int attempts = 0;
    int bytes_read;
    
    while (attempts < 3) {
        LoginRequest login_req;
        bytes_read =
            recv_all(client_socket, (char*)&login_req, sizeof(LoginRequest));
        if (bytes_read <= 0) {
            printf("[Client Handler] Connection closed before login.\n");
            break;
        }

        if (login_req.type != MSG_LOGIN) {
            printf("[Client Handler] ERROR: Expected Login packet, received type %d\n", login_req.type);
            break;
        }

        // The strings come from the network, so never trust them to be
        // null-terminated.
        login_req.trader_id[sizeof(login_req.trader_id) - 1] = '\0';
        login_req.pass[sizeof(login_req.pass) - 1] = '\0';

        string_id = std::string(login_req.trader_id);
        char pass[32];
        strcpy(pass, login_req.pass);
        char login_msg[64] = "Invalid credentials";

        if (pass_map.find(string_id) != pass_map.end() &&
            pass_map[string_id].password == (std::string)pass) {
            
            trader_id = pass_map[string_id].trader_code;

            std::lock_guard<std::mutex> lock(active_traders_lock);
            if (active_traders.find(trader_id) == active_traders.end()) {
                active_traders.insert(trader_id);
                status = true;
                strcpy(login_msg, "Login successful");
            } else {
                strcpy(login_msg, "Trader already logged in");
                printf("[Auth] Denied duplicate login attempt for Trader ID: %s (Code: %d)\n", string_id.c_str(), trader_id);
            }
        }

        // Send login status back to client.
        LoginResponse login_res;
        memset(&login_res, 0, sizeof(login_res));
        login_res.type = MSG_LOGIN_ACK;
        login_res.status = status;
        login_res.trader_code = trader_id;
        strcpy(login_res.message, login_msg);

        send_all(client_socket, (char*)&login_res, sizeof(LoginResponse));

        if (status) {
            break;
        }
        
        printf("[Auth] Failed login attempt for Trader ID: %s\n", string_id.c_str());
        attempts++;
    }

    if (!status) {
        {
            std::lock_guard<std::mutex> lock(active_sockets_lock);
            active_sockets.erase(client_socket);
        }
        close(client_socket);
        return;
    }

    printf("[Auth] Trader %s (Code %d) successfully logged in and established connection.\n", string_id.c_str(), trader_id);

    // Continuous multiplexing loop for processing incoming requests.
    while (1) {
        // Read the message_type first using recv_all (consumes 4 bytes)
        int message_type;
        bytes_read =
            recv_all(client_socket, (char*)&message_type, sizeof(int));

        if (bytes_read <= 0) {
            printf("[Client Handler] Trader %d gracefully disconnected.\n", trader_id);
            break;
        }

        // Decode packet type and route to the appropriate matching engine logic.
        if (message_type == MSG_BUY_ORDER || message_type == MSG_SELL_ORDER) {
            OrderRequest order;
            order.type = message_type;
            bytes_read =
                recv_all(client_socket, (char*)&order.trader_id, sizeof(OrderRequest) - sizeof(int));
            if (bytes_read <= 0) break;

            OrderACK order_ack;
            memset(&order_ack, 0, sizeof(order_ack));
            if (order.item_code < 1 || order.item_code > 10 || order.qty <= 0 || order.amount <= 0) {
                order_ack.type = MSG_ORDER_ACK;
                order_ack.status = false;
                strcpy(order_ack.message, "Invalid order parameters.");
            } else {
                if (order.type == MSG_BUY_ORDER) {
                    order_ack = process_buy_order(trader_id, order.item_code, order.qty, order.amount);
                } else {
                    order_ack = process_sell_order(trader_id, order.item_code, order.qty, order.amount);
                }
            }

            send_all(client_socket, (char*)&order_ack, sizeof(OrderACK));
        } else if (message_type == VIEW_ORDER_REQUEST) {
            OrderStatusRequest os_req;
            os_req.type = message_type;
            bytes_read = recv_all(client_socket, (char*)&os_req.trader_id,
                              sizeof(OrderStatusRequest) - sizeof(int));
            if (bytes_read <= 0) break;

            OrderStatusResponse os_res;
            os_res = get_order_status();
            send_all(client_socket, (char*)&os_res, sizeof(OrderStatusResponse));
        } else if (message_type == VIEW_TRADE_REQUEST) {
            TradeStatusRequest ts_req;
            ts_req.type = message_type;
            bytes_read = recv_all(client_socket, (char*)&ts_req.trader_id,
                              sizeof(TradeStatusRequest) - sizeof(int));
            if (bytes_read <= 0) break;

            TradeStatusResponse ts_res;
            ts_res = get_trade_status(trader_id);

            send_all(client_socket, (char*)&ts_res, sizeof(TradeStatusResponse));
        } else if (message_type == MSG_LOGOUT_REQUEST) {
            printf("[Client Handler] Trader %d requested logout.\n", trader_id);
            int32_t logout_ack = MSG_LOGOUT_ACK;
            send_all(client_socket, (char*)&logout_ack, sizeof(int32_t));
            break;
        } else {
            printf("[Client Handler] ERROR: Unrecognized packet type %d received! Disconnecting to prevent infinite loop.\n", message_type);
            break;
        }
    }

    // Cleanup session when client disconnects
    {
        std::lock_guard<std::mutex> lock(active_traders_lock);
        active_traders.erase(trader_id);
    }
    printf("[Server] Trader %d session closed and removed from active list.\n", trader_id);

    {
        std::lock_guard<std::mutex> lock(active_sockets_lock);
        active_sockets.erase(client_socket);
    }
    close(client_socket);
}

int main(int argc, char* argv[]) {
    // Prototype: <executable code> <Server Port number>
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        exit(1);
    }

    int port = strtol(argv[1], NULL, 10);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Invalid port number.\n");
        exit(1);
    }

    // Register signal handler for graceful shutdown
    signal(SIGINT, handle_sigint);

    // A client that vanishes mid-reply must not kill the whole server: let
    // send() return an error instead of raising SIGPIPE.
    signal(SIGPIPE, SIG_IGN);

    // Load valid trader credentials into memory on startup.
    std::ifstream file("data/traders.txt");
    if (!file) {
        fprintf(stderr, "Cannot open data/traders.txt. Run the server from the project root.\n");
        exit(1);
    }
    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        
        std::istringstream iss(line);
        std::string tid;
        std::string pass;
        int tcode;
        if (iss >> tid >> pass >> tcode) {
            TraderCred cred;
            cred.password = pass;
            cred.trader_code = tcode;
            pass_map[tid] = cred;
        }
    }
    file.close();

    // Create IPv4 TCP socket.
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("[Server] Socket creation failed");
        exit(1);
    }
    
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    global_server_fd = server_fd;

    // Configure server address and bind socket.
    struct sockaddr_in address;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port);

    if (bind(server_fd, (struct sockaddr*)&address,
             (socklen_t)sizeof(address)) < 0) {
        perror("[Server] Socket binding failed");
        exit(1);
    }

    // Start listening for incoming connections.
    listen(server_fd, 5);

    printf("[Server] Initialization complete. Listening for connections on port %d...\n", port);

    while (1) {
        // Accept new connections and dispatch to a detached worker thread.
        int addrlen = sizeof(address);
        int client_socket =
            accept(server_fd, (struct sockaddr*)&address, (socklen_t*)&addrlen);
            
        if (client_socket < 0) continue;

        // Spawn detached thread for independent client execution.
        std::thread t(client_handler, client_socket);
        t.detach();
    }

    return 0;
}
