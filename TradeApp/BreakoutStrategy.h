#pragma once
#include "Strategy.h"

class BreakoutStrategy : public Strategy
{
public:
    Signal evaluate(const MarketData& data) override
    {
        if (data.price > data.resistance)
            return Signal::BUY;

        return Signal::NONE;
    }
};