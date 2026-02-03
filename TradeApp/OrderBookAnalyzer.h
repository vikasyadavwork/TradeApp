#pragma once
#include <string>
#include "MarketData.h"

class OrderBookAnalyzer
{
public:
    static void analyze(const std::string& response, MarketData& data);
};