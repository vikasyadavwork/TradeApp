#pragma once

#include <deque>
#include <iostream>
#include "Strategy.h"

class LiquiditySweepStrategy
{
private:

    std::deque<double> highs;
    std::deque<double> lows;

    const int LOOKBACK = 20;

    double lastHigh = 0;
    double lastLow = 0;

public:

    Signal evaluate(const MarketData& data)
    {
        highs.push_back(data.resistance);
        lows.push_back(data.support);

        if (highs.size() > LOOKBACK)
            highs.pop_front();

        if (lows.size() > LOOKBACK)
            lows.pop_front();

        if (highs.size() < LOOKBACK)
            return Signal::NONE;

        double rangeHigh = *std::max_element(highs.begin(), highs.end());
        double rangeLow = *std::min_element(lows.begin(), lows.end());

        // ===== SELL LIQUIDITY SWEEP =====
        if (data.resistance > rangeHigh && data.price < rangeHigh)
        {
            std::cout << "[SWEEP] Liquidity grab above resistance\n";
            return Signal::SELL;
        }

        // ===== BUY LIQUIDITY SWEEP =====
        if (data.support < rangeLow && data.price > rangeLow)
        {
            std::cout << "[SWEEP] Liquidity grab below support\n";
            return Signal::BUY;
        }

        return Signal::NONE;
    }
};