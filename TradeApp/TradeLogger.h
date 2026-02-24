#pragma once
#include <fstream>
#include <iostream>
#include <ctime>
#include <cstdint>
#include "json.hpp"

class TradeLogger
{
private:
    nlohmann::json log;

    // Ensure array exists before push
    void ensureArray(const std::string& key)
    {
        if (!log.contains(key))
            log[key] = nlohmann::json::array();
    }

    std::int64_t getTimestamp()
    {
        return static_cast<std::int64_t>(std::time(nullptr));
    }

public:

    // =========================
    // CANDLE
    // =========================
    void logCandle(double price, double rsi, double vwap)
    {
        ensureArray("candles");

        log["candles"].push_back({
            {"time", getTimestamp()},
            {"price", price},
            {"rsi", rsi},
            {"vwap", vwap}
            });
    }

    // =========================
    // INDICATORS
    // =========================
    void logIndicators(
        double price,
        double rsi,
        double vwap,
        double support,
        double resistance,
        double atr,
        double ema50,
        double adx,
        bool volumeSpike)
    {
        ensureArray("indicators");

        log["indicators"].push_back({
            {"time", getTimestamp()},
            {"price", price},
            {"rsi", rsi},
            {"vwap", vwap},
            {"support", support},
            {"resistance", resistance},
            {"atr", atr},
            {"ema50", ema50},
            {"adx", adx},
            {"volumeSpike", volumeSpike}
            });
    }

    // =========================
    // ORDER BOOK
    // =========================
    void logOrderBook(
        double buyPressure,
        double sellPressure,
        double imbalance)
    {
        ensureArray("orderbook");

        log["orderbook"].push_back({
            {"time", getTimestamp()},
            {"buyPressure", buyPressure},
            {"sellPressure", sellPressure},
            {"imbalance", imbalance}
            });
    }

    // =========================
    // SIGNAL
    // =========================
    void logSignal(
        const std::string& type,
        double price,
        double probability)
    {
        ensureArray("signals");

        log["signals"].push_back({
            {"time", getTimestamp()},
            {"type", type},
            {"price", price},
            {"probability", probability}
            });
    }

    // =========================
    // TRADE
    // =========================
    void logTrade(
        double entry,
        double exit,
        double profit,
        const std::string& direction)
    {
        ensureArray("trades");

        log["trades"].push_back({
            {"time", getTimestamp()},
            {"entry", entry},
            {"exit", exit},
            {"profit", profit},
            {"direction", direction}
            });
    }

    // =========================
    // SAVE (SAFE)
    // =========================
    void save(const std::string& filename)
    {
        std::ofstream file(filename);

        if (!file.is_open())
        {
            std::cout << "[LOGGER ERROR] Cannot open file\n";
            return;
        }

        file << log.dump(4);

        std::cout << "[LOGGER] Saved " << filename << "\n";
    }

    // =========================
    // CLEAR
    // =========================
    void clear()
    {
        log = nlohmann::json::object();
    }

    // =========================
    // GET JSON
    // =========================
    nlohmann::json get() const
    {
        return log;
    }
};
