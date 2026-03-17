#pragma once

#include <vector>
#include <string>
#include <random>
#include <chrono>

#include "json.hpp"

class BacktestFeed
{
public:

    static std::vector<std::string> generateResponses(int count = 375)
    {
        std::vector<std::string> responses;

        std::random_device rd;
        std::mt19937 rng(rd());

        std::normal_distribution<double> noise(0.0, 0.5);

        std::uniform_real_distribution<double> volumeDist(1000, 8000);
        std::uniform_real_distribution<double> bookDist(200, 2500);

        std::uniform_real_distribution<double> chance(0.0, 1.0);

        double price = 50 + (rng() % 200);

        double vwapPV = 0;
        double totalVolume = 0;

        int startMinute = 9 * 60 + 15;

        enum Trend
        {
            UP,
            DOWN,
            SIDEWAYS
        };

        Trend trend = SIDEWAYS;

        int trendRemaining = 30;

        for (int i = 0; i < count; i++)
        {
            int minute = startMinute + i;

            int hour = minute / 60;
            int min = minute % 60;

            double volatility = 1.0;

            // ===== MARKET SESSION BEHAVIOR =====

            if (minute < (9 * 60 + 45))
                volatility = 2.2;     // opening volatility

            else if (minute < (12 * 60 + 30))
                volatility = 1.0;     // normal market

            else if (minute < (14 * 60))
                volatility = 0.6;     // lunch low volatility

            else if (minute < (15 * 60))
                volatility = 1.2;     // afternoon trend

            else
                volatility = 2.0;     // closing volatility

            // ===== TREND SWITCH =====

            if (trendRemaining <= 0)
            {
                int t = rng() % 3;

                if (t == 0) trend = UP;
                else if (t == 1) trend = DOWN;
                else trend = SIDEWAYS;

                trendRemaining = 20 + (rng() % 40);
            }

            trendRemaining--;

            double trendForce = 0;

            if (trend == UP)
                trendForce = 0.25;

            if (trend == DOWN)
                trendForce = -0.25;

            // ===== PRICE MOVEMENT =====

            price += trendForce + noise(rng) * volatility;

            // ===== MOMENTUM BREAKOUT =====

            if (chance(rng) < 0.02)
            {
                double spike = 2 + (rng() % 6);

                if (rng() % 2)
                    price += spike;
                else
                    price -= spike;
            }

            if (price < 5)
                price = 5;

            double high = price + std::abs(noise(rng) * volatility * 2);
            double low = price - std::abs(noise(rng) * volatility * 2);
            double close = price;

            // ===== VOLUME MODEL =====

            double volume = volumeDist(rng);

            if (minute < (9 * 60 + 45))
                volume *= 2.5; // opening volume

            if (minute > (15 * 60))
                volume *= 2;   // closing volume

            if (chance(rng) < 0.05)
                volume *= 4;   // random spike

            // ===== VWAP =====

            vwapPV += close * volume;
            totalVolume += volume;

            double vwap = vwapPV / totalVolume;

            nlohmann::json j;

            j["status"] = "SUCCESS";

            j["payload"]["last_price"] = close;
            j["payload"]["volume"] = volume;
            j["payload"]["average_price"] = vwap;

            j["payload"]["ohlc"]["open"] = price;
            j["payload"]["ohlc"]["high"] = high;
            j["payload"]["ohlc"]["low"] = low;
            j["payload"]["ohlc"]["close"] = close;

            // ===== ORDERBOOK =====

            double totalBuy = 0;
            double totalSell = 0;

            for (int k = 0; k < 5; k++)
            {
                nlohmann::json buy;
                nlohmann::json sell;

                double bq = bookDist(rng);
                double sq = bookDist(rng);

                buy["price"] = close - 0.03 * (k + 1);
                buy["quantity"] = bq;

                sell["price"] = close + 0.03 * (k + 1);
                sell["quantity"] = sq;

                totalBuy += bq;
                totalSell += sq;

                j["payload"]["depth"]["buy"].push_back(buy);
                j["payload"]["depth"]["sell"].push_back(sell);
            }

            // ===== ORDERBOOK IMBALANCE =====

            if (chance(rng) < 0.1)
                totalBuy *= 2;

            if (chance(rng) < 0.1)
                totalSell *= 2;

            j["payload"]["total_buy_quantity"] = totalBuy;
            j["payload"]["total_sell_quantity"] = totalSell;

            j["time"] = std::to_string(hour) + ":" + std::to_string(min);

            responses.push_back(j.dump());
        }

        return responses;
    }
};