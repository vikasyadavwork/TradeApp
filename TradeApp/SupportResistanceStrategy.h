#pragma once
#include "Strategy.h"

class SupportResistanceStrategy : public Strategy
{
public:
    Signal evaluate(const MarketData& data) override
    {
        if (data.price <= data.support)
            return Signal::BUY;

        if (data.price >= data.resistance)
            return Signal::SELL;

        return Signal::NONE;
    }
};