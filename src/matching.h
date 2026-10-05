#ifndef MATCHING_H
#define MATCHING_H

/*
 * matching.h
 *
 * This file defines the data structures for the Order Books and Trade History,
 * and declares the functions that the server will call to process orders.
 */

#include "protocol.h"

// A resting order in one of the buy/sell queues
typedef struct Order {
    int32_t trader_id;
    int32_t qty;
    int32_t price;
} Order;

/*
 * process_buy_order
 *
 * Takes a buy request, attempts to match it against the sell queue for the
 * item, and updates the queues and trade history accordingly.
 *
 * @param trader_id: ID of the buyer
 * @param item_code: The item being bought
 * @param qty: Quantity
 * @param price: Max price willing to pay
 */
OrderACK process_buy_order(int32_t trader_id, int32_t item_code, int32_t qty, int32_t price);

/*
 * process_sell_order
 *
 * Similar to process_buy_order, but for sell requests.
 */
OrderACK process_sell_order(int32_t trader_id, int32_t item_code, int32_t qty, int32_t price);

// Best buy/sell price for every item, with the total quantity at that price.
OrderStatusResponse get_order_status();

// The most recent trades (up to 50) that involve trader_id, oldest first.
TradeStatusResponse get_trade_status(int32_t trader_id);

#endif
