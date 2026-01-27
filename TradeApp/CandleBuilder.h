#pragma once
#include "Candle.h"
#include <vector>

class CandleBuilder
{
private:
    Candle currentCandle;
    bool hasCandle = false;
    int timeframe; // seconds
    std::vector<Candle> candles;

public:
    CandleBuilder(int tfSeconds);

    bool update(double price, std::time_t timestamp);

    const std::vector<Candle>& getCandles() const;
    std::vector<Candle>& getCandlesMutable()
    {
        return candles;
    }
};