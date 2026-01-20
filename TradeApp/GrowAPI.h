#pragma once
#include <string>

class GrowAPI
{
private:
    std::string accessToken;
    std::string baseURL;
    bool liveTradingEnabled = false;

public:
    explicit GrowAPI(std::string token, bool enableLiveTrading = false);

    std::string getQuote(std::string exchange,
        std::string segment,
        std::string symbol);

    std::string placeOrder(std::string symbol,
        int qty,
        std::string side);

    std::string getHistoricalCandles(std::string exchange,
        std::string segment,
        std::string symbol,
        std::string startTime,
        std::string endTime,
        std::string interval);
};
