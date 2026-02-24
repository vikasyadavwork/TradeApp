#pragma once

#include <iostream>
#include <algorithm>

enum class Position
{
    FLAT,
    LONG,
    SHORT
};

struct Trade
{
    double entry = 0;
    double exit = 0;
    bool isLong = true;

    double size = 1.0;

    double profit() const
    {
        double p = isLong ? (exit - entry)
            : (entry - exit);

        return p * size;
    }
};

class PositionManager
{
public:

    Position position = Position::FLAT;

    double entryPrice = 0;
    double stopPrice = 0;
    double targetPrice = 0;

    double highestPrice = 0;
    double lowestPrice = 0;

    double currentSize = 1.0;

    int barsInTrade = 0;

    bool targetExtended = false;   // 🔥 NEW

    // Risk parameters
    double atrMultiplierSL = 2.0;
    double atrMultiplierTP = 3.0;
    double atrTrail = 1.8;

    int maxBarsInTrade = 45;

    //---------------------------------------------------
    // Kelly Position Sizing
    //---------------------------------------------------

    double computePositionSize(double probability)
    {
        double rewardRisk = 1.5;

        double kelly =
            (probability * rewardRisk - (1 - probability)) /
            rewardRisk;

        kelly = std::max(0.0, kelly);

        kelly *= 0.5;

        kelly = std::max(0.1, std::min(kelly, 1.0));

        return kelly;
    }

    //---------------------------------------------------
    // UPDATE POSITION
    //---------------------------------------------------

    bool update(double price, double atr, Trade& closedTrade)
    {
        if (position == Position::FLAT)
            return false;

        atr = std::max(atr, 0.01);

        barsInTrade++;

        bool exitTrade = false;
        std::string reason;

        //---------------------------------------------------
        // LONG POSITION
        //---------------------------------------------------

        if (position == Position::LONG)
        {
            highestPrice = std::max(highestPrice, price);

            double profit = price - entryPrice;

            // Break-even
            if (profit > atr * 1.2)
                stopPrice = std::max(stopPrice, entryPrice);

            // Profit lock
            if (profit > atr * 2.0)
                stopPrice = std::max(stopPrice, entryPrice + atr * 0.6);

            // 🔥 TARGET EXTENSION LOGIC
            if (price >= targetPrice)
            {
                if (!targetExtended)
                {
                    std::cout << "[INFO] Target reached -> extending LONG\n";

                    stopPrice = std::max(stopPrice, price - atr * 1.0);
                    targetPrice = price + atr * atrMultiplierTP;

                    targetExtended = true;
                }
                else
                {
                    targetPrice = std::max(targetPrice, price + atr * 1.5);
                }
            }

            // Trailing stop
            if (profit > atr * 0.5)
            {
                double trail = highestPrice - atr * atrTrail;
                stopPrice = std::max(stopPrice, trail);
            }

            // Trend failure
            if (price < entryPrice - atr * 1.5)
            {
                exitTrade = true;
                reason = "TREND FAILURE";
            }

            // Stop hit
            if (price <= stopPrice)
            {
                exitTrade = true;
                reason = "STOP HIT";
            }
        }

        //---------------------------------------------------
        // SHORT POSITION
        //---------------------------------------------------

        if (position == Position::SHORT)
        {
            lowestPrice = std::min(lowestPrice, price);

            double profit = entryPrice - price;

            // Break-even
            if (profit > atr * 1.2)
                stopPrice = std::min(stopPrice, entryPrice);

            // Profit lock
            if (profit > atr * 2.0)
                stopPrice = std::min(stopPrice, entryPrice - atr * 0.6);

            // 🔥 TARGET EXTENSION LOGIC
            if (price <= targetPrice)
            {
                if (!targetExtended)
                {
                    std::cout << "[INFO] Target reached -> extending SHORT\n";

                    stopPrice = std::min(stopPrice, price + atr * 1.0);
                    targetPrice = price - atr * atrMultiplierTP;

                    targetExtended = true;
                }
                else
                {
                    targetPrice = std::min(targetPrice, price - atr * 1.5);
                }
            }

            // Trailing stop
            if (profit > atr * 0.5)
            {
                double trail = lowestPrice + atr * atrTrail;
                stopPrice = std::min(stopPrice, trail);
            }

            // Trend failure
            if (price > entryPrice + atr * 1.5)
            {
                exitTrade = true;
                reason = "TREND FAILURE";
            }

            // Stop hit
            if (price >= stopPrice)
            {
                exitTrade = true;
                reason = "STOP HIT";
            }
        }

        //---------------------------------------------------
        // TIME EXIT
        //---------------------------------------------------

        if (barsInTrade >= maxBarsInTrade)
        {
            exitTrade = true;
            reason = "TIME EXIT";
        }

        if (!exitTrade)
            return false;

        //---------------------------------------------------
        // CLOSE TRADE
        //---------------------------------------------------

        closedTrade.entry = entryPrice;
        closedTrade.exit = price;
        closedTrade.isLong = (position == Position::LONG);
        closedTrade.size = currentSize;

        std::cout
            << "[EXIT] "
            << reason
            << " price=" << price
            << " pnl=" << closedTrade.profit()
            << std::endl;

        reset();

        return true;
    }

    //---------------------------------------------------
    // OPEN LONG
    //---------------------------------------------------

    void openLong(double price, double atr, double probability)
    {
        atr = std::max(atr, 0.01);

        currentSize = computePositionSize(probability);

        position = Position::LONG;

        entryPrice = price;

        highestPrice = price;
        lowestPrice = price;

        stopPrice = price - atr * atrMultiplierSL;
        targetPrice = price + atr * atrMultiplierTP;

        targetExtended = false;   // 🔥 reset

        barsInTrade = 0;

        std::cout
            << "[OPEN LONG] entry=" << price
            << " size=" << currentSize
            << " stop=" << stopPrice
            << " target=" << targetPrice
            << " prob=" << probability
            << std::endl;
    }

    //---------------------------------------------------
    // OPEN SHORT
    //---------------------------------------------------

    void openShort(double price, double atr, double probability)
    {
        atr = std::max(atr, 0.01);

        currentSize = computePositionSize(probability);

        position = Position::SHORT;

        entryPrice = price;

        highestPrice = price;
        lowestPrice = price;

        stopPrice = price + atr * atrMultiplierSL;
        targetPrice = price - atr * atrMultiplierTP;

        targetExtended = false;   // 🔥 reset

        barsInTrade = 0;

        std::cout
            << "[OPEN SHORT] entry=" << price
            << " size=" << currentSize
            << " stop=" << stopPrice
            << " target=" << targetPrice
            << " prob=" << probability
            << std::endl;
    }

private:

    //---------------------------------------------------
    void reset()
    {
        position = Position::FLAT;

        entryPrice = 0;
        stopPrice = 0;
        targetPrice = 0;

        highestPrice = 0;
        lowestPrice = 0;

        currentSize = 1.0;

        targetExtended = false;

        barsInTrade = 0;
    }
};
