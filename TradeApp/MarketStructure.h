#pragma once
#include <deque>
#include <algorithm>

struct MarketStructure
{
    bool uptrend = false;
    bool downtrend = false;

    std::deque<double> prices;

    int lookback = 5;

    double lastHigh = 0;
    double lastLow = 0;

    double prevHigh = 0;
    double prevLow = 0;

    //------------------------------------------------
    // UPDATE PRICE
    //------------------------------------------------

    void update(double price)
    {
        prices.push_back(price);

        if (prices.size() > lookback)
            prices.pop_front();

        if (prices.size() < lookback)
            return;

        double p1 = prices[0];
        double p2 = prices[1];
        double p3 = prices[2];
        double p4 = prices[3];
        double p5 = prices[4];

        //------------------------------------------------
        // SWING HIGH
        //------------------------------------------------

        if (p3 > p2 && p3 > p1 && p3 > p4 && p3 > p5)
        {
            prevHigh = lastHigh;
            lastHigh = p3;
        }

        //------------------------------------------------
        // SWING LOW
        //------------------------------------------------

        if (p3 < p2 && p3 < p1 && p3 < p4 && p3 < p5)
        {
            prevLow = lastLow;
            lastLow = p3;
        }

        //------------------------------------------------
        // TREND DETECTION
        //------------------------------------------------

        if (lastHigh > prevHigh && lastLow > prevLow)
        {
            uptrend = true;
            downtrend = false;
        }
        else if (lastHigh < prevHigh && lastLow < prevLow)
        {
            uptrend = false;
            downtrend = true;
        }
    }

    //------------------------------------------------
    // HIGHER HIGH
    //------------------------------------------------

    bool isHigherHigh() const
    {
        return lastHigh > prevHigh && prevHigh != 0;
    }

    //------------------------------------------------
    // LOWER LOW
    //------------------------------------------------

    bool isLowerLow() const
    {
        return lastLow < prevLow && prevLow != 0;
    }

    //------------------------------------------------
    // HIGHER LOW
    //------------------------------------------------

    bool isHigherLow() const
    {
        return lastLow > prevLow && prevLow != 0;
    }

    //------------------------------------------------
    // LOWER HIGH
    //------------------------------------------------

    bool isLowerHigh() const
    {
        return lastHigh < prevHigh && prevHigh != 0;
    }
};