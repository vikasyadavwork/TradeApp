#pragma once

#include <vector>
#include <iostream>
#include <ctime>
#include <algorithm>
#include <iomanip>

#include "json.hpp"
#include "TradingEngine.h"
#include "ConsolePriceChart.h"
#include "GrowAPI.h"
#include <sstream>


#include <string>
#include <random>

class Backtester
{
public:

    static std::vector<std::string> fetchFromGrowAPI(
        GrowAPI& api,
        const std::string& symbol)
    {
        std::vector<std::string> responses;

        std::string result = api.getHistoricalCandles(
            "NSE",
            "CASH",
            "NSE-" + symbol,
            "2026-03-17%2009:15:00",
            "2026-03-17%2015:30:00",
            "1minute");

        auto j = nlohmann::json::parse(result);

        if (!j.contains("payload"))
        {
            std::cout << "API ERROR: " << result << "\n";
            return responses;
        }

        auto candles = j["payload"]["candles"];

        double vwapPV = 0;
        double totalVolume = 0;

        std::default_random_engine rng(std::random_device{}());
        std::uniform_real_distribution<double> noise(-0.02, 0.02);

        for (auto& c : candles)
        {
            double open = c[1].get<double>();
            double high = c[2].get<double>();
            double low = c[3].get<double>();
            double close = c[4].get<double>();
            double volume = c[5].get<double>();

            //--------------------------------------------------
            // VWAP (using typical price)
            //--------------------------------------------------

            double typical = (high + low + close) / 3.0;

            vwapPV += typical * volume;
            totalVolume += volume;

            double vwap = vwapPV / totalVolume;

            //--------------------------------------------------
            // Estimate buying / selling pressure
            //--------------------------------------------------

            double range = std::max(high - low, 0.01);

            double pressure = (close - open) / range;

            pressure = std::max(-1.0, std::min(1.0, pressure));

            double baseQty = volume / 10.0;

            double buyQty = baseQty * (1.0 + pressure);
            double sellQty = baseQty * (1.0 - pressure);

            //--------------------------------------------------
            // Bid / Ask spread simulation
            //--------------------------------------------------

            double spread = 0.02 + std::abs(noise(rng));

            double bestBid = close - spread;
            double bestAsk = close + spread;

            //--------------------------------------------------
            // Create tick structure
            //--------------------------------------------------

            nlohmann::json tick;

            tick["status"] = "SUCCESS";

            tick["payload"]["last_price"] = close;
            tick["payload"]["volume"] = volume;
            tick["payload"]["average_price"] = vwap;

            tick["payload"]["best_bid"] = bestBid;
            tick["payload"]["best_ask"] = bestAsk;

            //--------------------------------------------------
            // OHLC
            //--------------------------------------------------

            tick["payload"]["ohlc"]["open"] = open;
            tick["payload"]["ohlc"]["high"] = high;
            tick["payload"]["ohlc"]["low"] = low;
            tick["payload"]["ohlc"]["close"] = close;

            //--------------------------------------------------
            // Orderbook depth (synthetic)
            //--------------------------------------------------

            for (int k = 0; k < 5; k++)
            {
                double buyPrice = bestBid - 0.05 * k;
                double sellPrice = bestAsk + 0.05 * k;

                double buyDepth =
                    buyQty / 5.0 + (rng() % 200);

                double sellDepth =
                    sellQty / 5.0 + (rng() % 200);

                tick["payload"]["depth"]["buy"].push_back({
                    {"price", buyPrice},
                    {"quantity", buyDepth}
                    });

                tick["payload"]["depth"]["sell"].push_back({
                    {"price", sellPrice},
                    {"quantity", sellDepth}
                    });
            }

            //--------------------------------------------------
            // Total book quantities
            //--------------------------------------------------

            tick["payload"]["total_buy_quantity"] = buyQty;
            tick["payload"]["total_sell_quantity"] = sellQty;

            tick["payload"]["timestamp"] = c[0];

            //--------------------------------------------------
            // Simulated trade count
            //--------------------------------------------------

            tick["payload"]["trade_count"] = volume / 50;

            responses.push_back(tick.dump());
        }

        return responses;
    }


    static void runBacktest(
        TradingEngine::TradingEngineConfig engineTemplate, GrowAPI& api)
    {
        const int RUNS = 1;

        TradingEngine::TradingEngineConfig totalStats{};

        std::cout << "\n========================================\n";
        std::cout << "        GROWW API BACKTEST STARTED\n";
        std::cout << "========================================\n";

        for (int run = 1; run <= RUNS; run++)
        {
            std::cout << "\n========= RUN " << run << " =========\n";

            TradingEngine::TradingEngineConfig engine = engineTemplate;
            auto responses = fetchFromGrowAPI(api, "ONGC");    

            if (responses.empty())
            {
                std::cout << "No candle data received.\n";
                return;
            }

            std::tm t{};
            t.tm_year = 124;
            t.tm_mon = 0;
            t.tm_mday = 1;
            t.tm_hour = 9;
            t.tm_min = 15;

            std::time_t time = mktime(&t);

            std::vector<double> prices;

            for (const auto& response : responses)
            {
                auto j = nlohmann::json::parse(response);

                double price =
                    j["payload"]["last_price"].get<double>();

                prices.push_back(price);

                std::string ts =
                    j["payload"]["timestamp"].get<std::string>();

                std::tm tm{};
                std::istringstream ss(ts);

                ss >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%S");

                std::time_t time = std::mktime(&tm);

                TradingEngine::processTick(
                    engine,
                    api,
                    "REDINGTON",
                    response,
                    time,
                    true
                );
            }

            std::cout << "\n=== RUN " << run << " FINISHED ===\n";

        //    TradingEngine::printStatistics(engine);

            ConsolePriceChart::draw(prices);

            totalStats.totalTrades += engine.totalTrades;
            totalStats.wins += engine.wins;
            totalStats.losses += engine.losses;

            totalStats.totalWin += engine.totalWin;
            totalStats.totalLoss += engine.totalLoss;

            totalStats.totalProfit += engine.totalProfit;

            if (engine.maxDrawdown > totalStats.maxDrawdown)
                totalStats.maxDrawdown = engine.maxDrawdown;
        }

        std::cout << "\n====================================================\n";
        std::cout << "           FINAL PERFORMANCE             \n";
        std::cout << "====================================================\n";

        double winRate =
            totalStats.totalTrades > 0 ?
            (double)totalStats.wins /
            totalStats.totalTrades * 100.0 : 0;

        double avgWin =
            totalStats.wins > 0 ?
            totalStats.totalWin /
            totalStats.wins : 0;

        double avgLoss =
            totalStats.losses > 0 ?
            totalStats.totalLoss /
            totalStats.losses : 0;

        double profitFactor =
            totalStats.totalLoss > 0 ?
            totalStats.totalWin /
            totalStats.totalLoss : 0;

        std::cout << "Total Trades     : "
            << totalStats.totalTrades << "\n";
        std::cout << "Wins             : "
            << totalStats.wins << "\n";
        std::cout << "Losses           : "
            << totalStats.losses << "\n";
        std::cout << "Win Rate         : "
            << winRate << " %\n";
        std::cout << "Total Profit     : "
            << totalStats.totalProfit << "\n";
        std::cout << "Average Win      : "
            << avgWin << "\n";
        std::cout << "Average Loss     : "
            << avgLoss << "\n";
        std::cout << "Profit Factor    : "
            << profitFactor << "\n";
        std::cout << "Max Drawdown     : "
            << totalStats.maxDrawdown << "\n";

        std::cout << "====================================================\n";
    }
};