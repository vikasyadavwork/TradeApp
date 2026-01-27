#pragma once
#include <string>
#include "Strategy.h"

class MarketDataParser
{
public:
    static MarketData parse(const std::string& jsonResponse);
};