#pragma once

struct MarketData
{
    double price;
    double open;
    double previousClose;
    double dayHigh;
    double dayLow;
    double volume;
    double changePercent;
    double rsi;
    double support;
    double resistance;
    bool volumeSpike;

    double adx;

    double buyPressure;
    double sellPressure;
    double weeklyAverage;
    double ema50;
    double atr;

    double vwap;
};
