#pragma once
#include "MarketData.h"

enum class Signal
{
    NONE,
    BUY,
    SELL
};

class Strategy
{
public:
    virtual Signal evaluate(const MarketData& data) = 0;
};