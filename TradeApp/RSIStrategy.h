#pragma once
#include "Strategy.h"

class RSIStrategy : public Strategy
{
public:
    Signal evaluate(const MarketData& data) override
    {
        if (data.rsi < 30)
            return Signal::BUY;

        if (data.rsi > 70)
            return Signal::SELL;

        return Signal::NONE;
    }
};