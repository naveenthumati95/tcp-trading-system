#include "matching.h"

#include <cstring>
#include <cstdio>
#include <algorithm>
#include <list>
#include <mutex>

#include "protocol.h"

/*
 * matching.cpp
 *
 * This file implements the core trading logic. It should not contain any socket
 * code (send/recv). It just manipulates the order queues in memory.
 */

// Global memory structures for order books and trade history.
// These are accessed concurrently by multiple threads (clients).
std::list<Order> buy_queues[11];
std::list<Order> sell_queues[11];

std::mutex book_locks[11];

std::list<TradeRecord> trade_history;
std::mutex history_lock;

OrderACK process_buy_order(int32_t trader_id, int32_t item_code, int32_t qty, int32_t price) {
    OrderACK ack;
    memset(&ack, 0, sizeof(ack));
    ack.type = MSG_ORDER_ACK;
    ack.status = true;

    int matched_qty = 0;

    // Execute incoming buy order against resting sell orders.
    // Matches are made based on price-time priority.
    std::lock_guard<std::mutex> b_lock(book_locks[item_code]);
    auto itr = sell_queues[item_code].begin();
    while (itr != sell_queues[item_code].end() && qty > 0) {
        if (itr->price <= price) {
            int trade_qty = std::min(itr->qty, qty);

            qty -= trade_qty;
            matched_qty += trade_qty;
            itr->qty -= trade_qty;

            history_lock.lock();

            TradeRecord rcd;
            rcd.buyer_id = trader_id;
            rcd.seller_id = itr->trader_id;
            rcd.item_code = item_code;
            rcd.price = itr->price;
            rcd.qty = trade_qty;
            trade_history.emplace_back(rcd);

            history_lock.unlock();

            if (itr->qty == 0) {
                itr = sell_queues[item_code].erase(itr);
            } else {
                itr++;
            }
        } else {
            break;
        }
    }

    if (qty > 0) {
        Order rem;
        rem.price = price;
        rem.qty = qty;
        rem.trader_id = trader_id;

        auto itr = buy_queues[item_code].begin();
        while (itr != buy_queues[item_code].end()) {
            if (itr->price < price) {
                break;
            }
            itr++;
        }

        buy_queues[item_code].insert(itr, rem);
    }

    if (matched_qty > 0 && qty > 0) {
        snprintf(ack.message, sizeof(ack.message), "Partially matched %d unit(s); %d unit(s) added to buy queue.", matched_qty, qty);
    } else if (matched_qty > 0) {
        snprintf(ack.message, sizeof(ack.message), "Fully matched %d unit(s).", matched_qty);
    } else {
        snprintf(ack.message, sizeof(ack.message), "%d unit(s) added to buy queue.", qty);
    }
    return ack;
}

OrderACK process_sell_order(int32_t trader_id, int32_t item_code, int32_t qty, int32_t price) {
    OrderACK ack;
    memset(&ack, 0, sizeof(ack));
    ack.type = MSG_ORDER_ACK;
    ack.status = true;

    int matched_qty = 0;

    // Execute incoming sell order against resting buy orders.
    // Matches are made based on price-time priority.
    std::lock_guard<std::mutex> b_lock(book_locks[item_code]);
    auto itr = buy_queues[item_code].begin();
    while (itr != buy_queues[item_code].end() && qty > 0) {
        if (itr->price >= price) {
            int trade_qty = std::min(itr->qty, qty);

            qty -= trade_qty;
            matched_qty += trade_qty;
            itr->qty -= trade_qty;

            history_lock.lock();

            TradeRecord rcd;
            rcd.buyer_id = itr->trader_id;
            rcd.seller_id = trader_id;
            rcd.item_code = item_code;
            rcd.price = itr->price;
            rcd.qty = trade_qty;
            trade_history.emplace_back(rcd);

            history_lock.unlock();

            if (itr->qty == 0) {
                itr = buy_queues[item_code].erase(itr);
            } else {
                itr++;
            }
        } else {
            break;
        }
    }

    if (qty > 0) {
        Order rem;
        rem.price = price;
        rem.qty = qty;
        rem.trader_id = trader_id;

        auto itr = sell_queues[item_code].begin();
        while (itr != sell_queues[item_code].end()) {
            if (itr->price > price) {
                break;
            }
            itr++;
        }

        sell_queues[item_code].insert(itr, rem);
    }

    if (matched_qty > 0 && qty > 0) {
        snprintf(ack.message, sizeof(ack.message), "Partially matched %d unit(s); %d unit(s) added to sell queue.", matched_qty, qty);
    } else if (matched_qty > 0) {
        snprintf(ack.message, sizeof(ack.message), "Fully matched %d unit(s).", matched_qty);
    } else {
        snprintf(ack.message, sizeof(ack.message), "%d unit(s) added to sell queue.", qty);
    }
    return ack;
}

OrderStatusResponse get_order_status() {
    OrderStatusResponse ret;
    memset(&ret, 0, sizeof(OrderStatusResponse));

    ret.type = VIEW_ORDER_RESPONSE;
    for (int i = 1; i <= 10; i++) {
        std::lock_guard<std::mutex> b_lock(book_locks[i]);
        if (buy_queues[i].size() > 0) {
            auto it = buy_queues[i].begin();
            (ret.items)[i].best_buy_price = it->price;
            
            int agg_qty = 0;
            for (auto q_it = buy_queues[i].begin(); q_it != buy_queues[i].end() && q_it->price == it->price; ++q_it) {
                agg_qty += q_it->qty;
            }
            (ret.items)[i].best_buy_qty = agg_qty;
        }
        if (sell_queues[i].size() > 0) {
            auto it = sell_queues[i].begin();
            (ret.items)[i].best_sell_price = it->price;
            
            int agg_qty = 0;
            for (auto q_it = sell_queues[i].begin(); q_it != sell_queues[i].end() && q_it->price == it->price; ++q_it) {
                agg_qty += q_it->qty;
            }
            (ret.items)[i].best_sell_qty = agg_qty;
        }
    }
    return ret;
}

TradeStatusResponse get_trade_status(int32_t trader_id) {
    TradeStatusResponse ret;
    memset(&ret, 0, sizeof(TradeStatusResponse));
    ret.type = VIEW_TRADE_RESPONSE;

    std::lock_guard<std::mutex> lock(history_lock);

    // Walk backwards so that the newest 50 trades are kept, then restore
    // chronological order for display.
    auto it = trade_history.rbegin();
    while (it != trade_history.rend() && ret.num_trades < 50) {
        if (it->buyer_id == trader_id || it->seller_id == trader_id) {
            ret.trades[ret.num_trades] = *it;
            ret.num_trades++;
        }
        it++;
    }
    std::reverse(ret.trades, ret.trades + ret.num_trades);
    return ret;
}
