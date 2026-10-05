#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <fstream>
#include <map>
#include <string>
#include <sstream>

#include "protocol.h"

std::map<int, std::string> item_names;

/*
 * client.cpp
 *
 * This is the main client executable. It connects to the server,
 * handles login, and provides the interactive menu to the trader.
 */

void print_menu() {
    std::cout << "\n--- Trading Menu ---\n";
    std::cout << "1. Send Buy Request\n";
    std::cout << "2. Send Sell Request\n";
    std::cout << "3. View Order Status\n";
    std::cout << "4. View Trade Status\n";
    std::cout << "5. Exit\n";
    std::cout << "Choose an option: ";
}

int main(int argc, char* argv[]) {
    // Prototype: <executable code> <Server IP Address> <Server Port number>
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <IP> <port>\n", argv[0]);
        exit(1);
    }

    char* ip = argv[1];
    int port = strtol(argv[2], NULL, 10);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Invalid port number.\n");
        exit(1);
    }

    // Create a TCP socket.
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == -1) {
        perror("Client socket creation failed!");
        exit(1);
    }

    // Load item names
    std::ifstream file("data/items.txt");
    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        
        std::istringstream iss(line);
        int icode;
        std::string iname;
        if (iss >> icode >> iname) {
            item_names[icode] = iname;
        }
    }
    file.close();

    // Connect to the server.
    struct sockaddr_in serv_addr;
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(port);
    inet_pton(AF_INET, ip,
              &serv_addr.sin_addr);  // converting ip string to binary

    if (connect(sock, (struct sockaddr*)&serv_addr,
                (socklen_t)sizeof(serv_addr)) < 0) {
        perror("Connection failed!");
        exit(1);
    }

    // --- LOGIN PHASE ---
    int trader_id = 0; // Will be assigned by server
    char string_id[32];
    char pass[32];
    int attempts = 0;
    while (attempts < 3) {
        printf("Enter the trader id (e.g. alice): ");
        fgets(string_id, sizeof(string_id), stdin);
        string_id[strcspn(string_id, "\n")] = 0;
        printf("Enter the password: ");
        fgets(pass, sizeof(pass), stdin);
        pass[strcspn(pass, "\n")] = 0;

        // Build LoginRequest and send to server.
        LoginRequest login_req;
        login_req.type = MSG_LOGIN;
        strcpy(login_req.trader_id, string_id);
        strcpy(login_req.pass, pass);
        send_all(sock, (char*)&login_req, sizeof(LoginRequest));

        // Receive LoginResponse from server.
        LoginResponse login_res;
        int bytes_read = recv_all(sock, (char*)&login_res, sizeof(LoginResponse));

        if (bytes_read <= 0) {
            perror("Server disconnected or error occured!\n");
            exit(1);
        }

        if (login_res.type != MSG_LOGIN_ACK) {
            perror("Received an unexpected packet!\n");
            exit(1);
        }

        if (login_res.status) {
            trader_id = login_res.trader_code;
            printf(">> %s\n", login_res.message);
            break;
        } else {
            attempts++;
            if (attempts >= 3) {
                printf(">> Maximum login attempts exceeded. Exiting.\n");
                exit(1);
            } else {
                printf(">> Login failed: %s\n", login_res.message);
                printf("Please try again (%d attempts remaining).\n", 3 - attempts);
            }
        }
    }

    printf("Connected to server at %s:%d\n", ip, port);

    // Main Menu Loop
    int choice;
    int bytes_read;
    while (1) {
        print_menu();
        if (!(std::cin >> choice)) break;

        switch (choice) {
            case 1: {  // Process Buy Order
                OrderRequest buy_req;
                buy_req.type = MSG_BUY_ORDER;
                buy_req.trader_id = trader_id;
                printf("Enter Item code (1-10): ");
                scanf("%d", &buy_req.item_code);
                printf("Enter quantity to buy: ");
                scanf("%d", &buy_req.qty);
                printf("Enter max price willing to pay: ");
                scanf("%d", &buy_req.amount);

                if (buy_req.item_code < 1 || buy_req.item_code > 10 || buy_req.qty <= 0 || buy_req.amount <= 0) {
                    printf(">> ERROR: Invalid input. Item code must be 1-10, qty and price must be > 0.\n");
                    break;
                }

                send_all(sock, (char*)&buy_req, sizeof(buy_req));

                OrderACK buy_ack;
                bytes_read = recv_all(sock, (char*)&buy_ack, sizeof(buy_ack));

                if (bytes_read <= 0) {
                    perror("Server disconnected or error occured!\n");
                    exit(1);
                }

                if (buy_ack.type != MSG_ORDER_ACK) {
                    perror("Received an unexpected packet!\n");
                    exit(1);
                }

                if (buy_ack.status) {
                    printf(">> %s\n", buy_ack.message);
                } else {
                    printf(">> ERROR: %s\n", buy_ack.message);
                }
                break;
            }
            case 2: {  // Process Sell Order
                OrderRequest sell_req;
                sell_req.type = MSG_SELL_ORDER;
                sell_req.trader_id = trader_id;
                printf("Enter Item code (1-10): ");
                scanf("%d", &sell_req.item_code);
                printf("Enter quantity to sell: ");
                scanf("%d", &sell_req.qty);
                printf("Enter min price willing to accept: ");
                scanf("%d", &sell_req.amount);

                if (sell_req.item_code < 1 || sell_req.item_code > 10 || sell_req.qty <= 0 || sell_req.amount <= 0) {
                    printf(">> ERROR: Invalid input. Item code must be 1-10, qty and price must be > 0.\n");
                    break;
                }

                send_all(sock, (char*)&sell_req, sizeof(sell_req));

                OrderACK sell_ack;
                bytes_read = recv_all(sock, (char*)&sell_ack, sizeof(sell_ack));

                if (bytes_read <= 0) {
                    perror("Server disconnected or error occured!\n");
                    exit(1);
                }

                if (sell_ack.type != MSG_ORDER_ACK) {
                    perror("Received an unexpected packet!\n");
                    exit(1);
                }

                if (sell_ack.status) {
                    printf(">> %s\n", sell_ack.message);
                } else {
                    printf(">> ERROR: %s\n", sell_ack.message);
                }
                break;
            }
            case 3: {  // Request and display global Order Book status
                OrderStatusRequest os_req;
                os_req.type = VIEW_ORDER_REQUEST;
                os_req.trader_id = trader_id;

                send_all(sock, (char*)&os_req, sizeof(OrderStatusRequest));

                OrderStatusResponse os_res;
                bytes_read =
                    recv_all(sock, (char*)&os_res, sizeof(OrderStatusResponse));

                if (bytes_read <= 0) {
                    perror("Server disconnected or error occured!\n");
                    exit(1);
                }

                if (os_res.type != VIEW_ORDER_RESPONSE) {
                    perror("Received an unexpected packet!\n");
                    exit(1);
                }

                printf(
                    "\n================= ORDER BOOK STATUS "
                    "=================\n");
                printf(
                    "Item (Code/Name) | Best Buy (Qty @ Price) | Best Sell (Qty @ "
                    "Price)\n");
                printf(
                    "-------------------------------------------------------"
                    "----------------\n");
                for (int i = 1; i <= 10; i++) {
                    ItemStatus stat = os_res.items[i];
                    std::string name = item_names.count(i) ? item_names[i] : "Unknown";
                    std::string formatted_name = std::to_string(i) + " (" + name + ")";

                    printf("%-16s | ", formatted_name.c_str());

                    if (stat.best_buy_qty > 0) {
                        printf("%6d @ $%6d      | ", stat.best_buy_qty,
                               stat.best_buy_price);
                    } else {
                        printf("           -          | ");
                    }
                    if (stat.best_sell_qty > 0) {
                        printf("%6d @ $%6d\n", stat.best_sell_qty,
                               stat.best_sell_price);
                    } else {
                        printf("           -\n");
                    }
                }
                printf(
                    "====================================================="
                    "\n\n");
                break;
            }
            case 4: {  // Request and display personal Trade History
                TradeStatusRequest ts_req;
                ts_req.type = VIEW_TRADE_REQUEST;
                ts_req.trader_id = trader_id;

                send_all(sock, (char*)&ts_req, sizeof(TradeStatusRequest));

                TradeStatusResponse ts_res;
                bytes_read =
                    recv_all(sock, (char*)&ts_res, sizeof(TradeStatusResponse));

                if (bytes_read <= 0) {
                    perror("Server disconnected or error occured!\n");
                    exit(1);
                }

                if (ts_res.type != VIEW_TRADE_RESPONSE) {
                    perror("Received an unexpected packet!\n");
                    exit(1);
                }

                printf(
                    "\n==================== TRADE HISTORY "
                    "====================\n");
                printf("Type  | Item (Code/Name) | Qty | Price  | Counterparty\n");
                printf(
                    "-------------------------------------------------------"
                    "-----\n");

                for (int i = 0; i < ts_res.num_trades; i++) {
                    TradeRecord t = ts_res.trades[i];
                    std::string name = item_names.count(t.item_code) ? item_names[t.item_code] : "Unk";
                    std::string formatted_name = std::to_string(t.item_code) + " (" + name + ")";

                    // Check if the trader bought or sold
                    if (t.buyer_id == trader_id) {
                        printf("BUY  | %-16s | %3d | $%5d | Trader %d\n",
                               formatted_name.c_str(), t.qty, t.price, t.seller_id);
                    } else {
                        printf("SELL | %-16s | %3d | $%5d | Trader %d\n",
                               formatted_name.c_str(), t.qty, t.price, t.buyer_id);
                    }
                }
                printf(
                    "======================================================="
                    "\n\n");
                break;
            }
            case 5: {
                printf("Exiting...\n");
                int32_t logout_msg = MSG_LOGOUT_REQUEST;
                send_all(sock, (char*)&logout_msg, sizeof(int32_t));
                int32_t ack;
                recv_all(sock, (char*)&ack, sizeof(int32_t));
                printf("Logged out successfully.\n");
                shutdown(sock, SHUT_RDWR);
                close(sock);
                exit(0);
            }
            default: {
                printf("Invalid choice.\n");
            }
        }
    }

    return 0;
}
