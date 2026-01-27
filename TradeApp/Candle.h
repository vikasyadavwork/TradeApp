#pragma once
#include <ctime>

struct Candle
{
    double open;
    double high;
    double low;
    double close;
    double volume;

    std::time_t startTime;
};