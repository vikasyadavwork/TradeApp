#include "CandleBuilder.h"

CandleBuilder::CandleBuilder(int tfSeconds)
{
    timeframe = tfSeconds;
}

bool CandleBuilder::update(double price, std::time_t timestamp)
{
    if (!hasCandle)
    {
        currentCandle.open = price;
        currentCandle.high = price;
        currentCandle.low = price;
        currentCandle.close = price;
        currentCandle.startTime = timestamp;

        hasCandle = true;
        return false;
    }

    // update candle
    currentCandle.close = price;

    if (price > currentCandle.high)
        currentCandle.high = price;

    if (price < currentCandle.low)
        currentCandle.low = price;

    if (timestamp - currentCandle.startTime >= timeframe)
    {
        candles.push_back(currentCandle);

        hasCandle = false;

        return true; // candle finished
    }

    return false;
}

const std::vector<Candle>& CandleBuilder::getCandles() const
{
    return candles;
}