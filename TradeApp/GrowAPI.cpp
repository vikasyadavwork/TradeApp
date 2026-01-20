#include "GrowAPI.h"
#include "HttpClient.h"
#include <iostream>
#include <sstream>
#include <chrono>
#include <string>

// helper function to URL encode spaces
static std::string encodeTime(const std::string& time)
{
    std::string encoded = time;

    size_t pos = 0;
    while ((pos = encoded.find(" ", pos)) != std::string::npos)
    {
        encoded.replace(pos, 1, "%20");
        pos += 3;
    }

    return encoded;
}

std::string generateOrderRef()
{
    auto now = std::chrono::system_clock::now();

    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()).count();

    return "ALGO-" + std::to_string(ms % 100000000);
}

GrowAPI::GrowAPI(std::string token, bool enableLiveTrading)
{
    accessToken = token;
    baseURL = "https://api.groww.in/v1/";
    // This build is intentionally paper-trading only. Even an accidental
    // request to enable live trading is ignored until the code is explicitly
    // redesigned and re-reviewed for live-order safety.
    liveTradingEnabled = false;
    if (enableLiveTrading)
        std::cout << "[SIMULATION] Live-trading request ignored by compile-time policy\n";
}

std::string GrowAPI::getQuote(std::string exchange,
    std::string segment,
    std::string symbol)
{
    std::string url =
        baseURL + "live-data/quote?exchange=" +
        exchange +
        "&segment=" + segment +
        "&trading_symbol=" + symbol;

    //std::cout << "[REQUEST] " << url << std::endl;

    std::string response = HttpClient::GET(url, accessToken);

    //std::cout << "[RESPONSE] " << response << std::endl;

    return response;
}

std::string GrowAPI::placeOrder(
    std::string symbol,
    int qty,
    std::string side)
{
    if (!liveTradingEnabled)
    {
        std::cout << "[SIMULATION] Order blocked: " << side
            << " " << qty << " " << symbol << std::endl;
        return R"({"status":"SIMULATION","message":"order blocked"})";
    }

    std::stringstream body;

    std::string ref = generateOrderRef();

    body << "{"
        << "\"trading_symbol\":\"" << symbol << "\","
        << "\"quantity\":" << qty << ","
        << "\"transaction_type\":\"" << side << "\","
        << "\"exchange\":\"NSE\","
        << "\"segment\":\"CASH\","
        << "\"product\":\"MIS\","
        << "\"order_type\":\"MARKET\","
        << "\"validity\":\"DAY\","
        << "\"order_reference_id\":\"" << ref << "\""
        << "}";

    std::string url = baseURL + "order/create";

    std::cout << "[REQUEST] " << url << std::endl;
    std::cout << "[BODY] " << body.str() << std::endl;

    std::string response = HttpClient::POST(url, body.str(), accessToken);

    std::cout << "[RESPONSE] " << response << std::endl;

    return response;
}

std::string GrowAPI::getHistoricalCandles(
    std::string exchange,
    std::string segment,
    std::string symbol,
    std::string startTime,
    std::string endTime,
    std::string interval)
{
    // Encode timestamps properly
    startTime = encodeTime(startTime);
    endTime = encodeTime(endTime);

    // Encode '+' in timezone
    size_t pos;

    while ((pos = startTime.find("+")) != std::string::npos)
        startTime.replace(pos, 1, "%2B");

    while ((pos = endTime.find("+")) != std::string::npos)
        endTime.replace(pos, 1, "%2B");

    std::string url =
        baseURL +
        "historical/candles?"
        "exchange=" + exchange +
        "&segment=" + segment +
        "&groww_symbol=" + symbol +   // FIXED HERE
        "&start_time=" + startTime +
        "&end_time=" + endTime +
        "&candle_interval=" + interval;

    std::cout << "\n====================================\n";
    std::cout << "[HIST REQUEST]\n" << url << std::endl;
    std::cout << "====================================\n";

    std::string response = HttpClient::GET(url, accessToken);

    std::cout << "\n====================================\n";
    std::cout << "[HIST RESPONSE]\n" << response << std::endl;
    std::cout << "====================================\n";

    return response;
}
