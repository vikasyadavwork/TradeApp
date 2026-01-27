#include "MarketDataParser.h"
#include "json.hpp"

#include <sstream>
#include <iostream>
#include <cmath>
#include <limits>

using json = nlohmann::json;

static double safeNumber(const json& j, const std::string& key, double def = 0.0)
{
    if (!j.contains(key))
        return def;

    if (j[key].is_number())
        return j[key].get<double>();

    return def;
}

MarketData MarketDataParser::parse(const std::string& response)
{
    MarketData md{};

    try
    {
        json data = json::parse(response);

        if (!data.contains("status"))
            return md;

        if (data["status"] != "SUCCESS")
            return md;

        auto payload = data["payload"];

        // ================= PRICE =================

        md.price = safeNumber(payload, "last_price");

        // ================= VOLUME =================

        md.volume = safeNumber(payload, "volume");

        // ================= ORDERBOOK =================

        md.buyPressure =
            safeNumber(payload, "total_buy_quantity");

        md.sellPressure =
            safeNumber(payload, "total_sell_quantity");

        // ================= OHLC PARSE =================

        double open = md.price;
        double high = md.price;
        double low = md.price;
        double close = md.price;

        if (payload.contains("ohlc") && payload["ohlc"].is_object())
        {
            auto ohlc = payload["ohlc"];

            open = safeNumber(ohlc, "open", md.price);
            high = safeNumber(ohlc, "high", md.price);
            low = safeNumber(ohlc, "low", md.price);
            close = safeNumber(ohlc, "close", md.price);
        }

        md.open = open;
        md.previousClose = close;
        md.dayHigh = high;
        md.dayLow = low;
        const double reportedChange = safeNumber(
            payload, "day_change_perc",
            std::numeric_limits<double>::quiet_NaN());
        md.changePercent = std::isfinite(reportedChange)
            ? reportedChange
            : close > 0.0
            ? (md.price - close) * 100.0 / close : 0.0;

        md.support = low;
        md.resistance = high;

        // ================= VWAP =================

        double typicalPrice =
            (high + low + close) / 3.0;

        md.vwap = safeNumber(payload, "average_price", typicalPrice);
        if (md.vwap <= 0) md.vwap = md.price;

        // ================= DEFAULTS =================

        md.rsi = 50;
        md.volumeSpike = false;

        md.weeklyAverage = md.vwap;
        md.ema50 = md.vwap;
    }
    catch (const std::exception& e)
    {
        std::cout
            << "[ERROR] MarketDataParser "
            << e.what()
            << std::endl;
    }

    return md;
}
