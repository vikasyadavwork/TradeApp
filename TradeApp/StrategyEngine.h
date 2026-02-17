#pragma once

#include <deque>
#include <cmath>
#include <iostream>
#include <algorithm>

#include "IndicatorEngine.h"
#include "SupportResistanceStrategy.h"
#include "BreakoutStrategy.h"
#include "RSIStrategy.h"
#include "LiquiditySweepStrategy.h"
#include "MarketStructure.h"

struct SignalResult
{
    Signal signal = Signal::NONE;
    double probability = 0.0;
};

class StrategyEngine
{
private:

    SupportResistanceStrategy srStrategy;
    BreakoutStrategy breakoutStrategy;
    RSIStrategy rsiStrategy;
    LiquiditySweepStrategy sweepStrategy;
    MarketStructure structure;

    std::deque<double> priceHistory;

    double ema20 = 0;
    double ema50 = 0;

    bool emaInitialized = false;

    int cooldownBars = 30;
    int barsSinceTrade = 100;

    double imbalanceEMA = 1.0;

    double pUpEMA = 0.0;
    double pDownEMA = 0.0;

    int trendConfidence = 0;
    Signal dominantTrend = Signal::NONE;

    //------------------------------------------------
    double computeEMA(double price, double prev, int period)
    {
        double alpha = 2.0 / (period + 1);
        return alpha * price + (1 - alpha) * prev;
    }

    //------------------------------------------------
    double computeMomentum()
    {
        if (priceHistory.size() < 6)
            return 0;

        double oldPrice = priceHistory[priceHistory.size() - 6];
        double newPrice = priceHistory.back();

        return (newPrice - oldPrice) / oldPrice;
    }

public:

    SignalResult evaluate(const MarketData& data, int hour, int minute)
    {
        barsSinceTrade++;

        structure.update(data.price);

        priceHistory.push_back(data.price);
        if (priceHistory.size() > 120)
            priceHistory.pop_front();

        //------------------------------------------------
        // EMA INIT
        //------------------------------------------------

        if (!emaInitialized)
        {
            ema20 = data.price;
            ema50 = data.price;
            emaInitialized = true;
        }

        ema20 = computeEMA(data.price, ema20, 20);
        ema50 = computeEMA(data.price, ema50, 50);

        double emaGap = fabs(ema20 - ema50) / data.price;

        bool upTrendRaw = ema20 > ema50 && emaGap > 0.001;
        bool downTrendRaw = ema20 < ema50 && emaGap > 0.001;

        //------------------------------------------------
        // 🔥 HARD TREND FILTER
        //------------------------------------------------

        if (!(upTrendRaw || downTrendRaw))
        {
            std::cout << "[FILTER] No trend\n";
            return { Signal::NONE, 0 };
        }

        //------------------------------------------------
        // 🔥 HARD ADX FILTER
        //------------------------------------------------

        if (data.adx < 25)
        {
            std::cout << "[FILTER] Weak trend (ADX)\n";
            return { Signal::NONE, 0 };
        }

        //------------------------------------------------
        // COOLDOWN
        //------------------------------------------------

        if (barsSinceTrade < cooldownBars)
        {
            std::cout << "[FILTER] Cooldown\n";
            return { Signal::NONE, 0 };
        }

        //------------------------------------------------
        // ORDERBOOK
        //------------------------------------------------

        double imbalance = 1.0;
        if (data.sellPressure > 0)
            imbalance = data.buyPressure / data.sellPressure;

        imbalanceEMA = 0.2 * imbalance + 0.8 * imbalanceEMA;
        imbalance = imbalanceEMA;

        //------------------------------------------------
        // MOMENTUM
        //------------------------------------------------

        double momentum = computeMomentum();

        //------------------------------------------------
        // 🔥 HARD QUALITY FILTERS
        //------------------------------------------------

        if (upTrendRaw)
        {
            if (momentum < 0.001)
            {
                std::cout << "[FILTER] Weak BUY momentum\n";
                return { Signal::NONE, 0 };
            }

            if (imbalance < 1.2)
            {
                std::cout << "[FILTER] Weak BUY pressure\n";
                return { Signal::NONE, 0 };
            }
        }

        if (downTrendRaw)
        {
            if (momentum > -0.001)
            {
                std::cout << "[FILTER] Weak SELL momentum\n";
                return { Signal::NONE, 0 };
            }

            if (imbalance > 0.85)
            {
                std::cout << "[FILTER] Weak SELL pressure\n";
                return { Signal::NONE, 0 };
            }
        }

        //------------------------------------------------
        // PROBABILITY MODEL
        //------------------------------------------------

        double pUp = 0;
        double pDown = 0;

        if (upTrendRaw) pUp += 0.4;
        if (downTrendRaw) pDown += 0.4;

        if (momentum > 0.002) pUp += 0.2;
        if (momentum < -0.002) pDown += 0.2;

        if (imbalance > 1.4) pUp += 0.2;
        if (imbalance < 0.7) pDown += 0.2;

        if (data.rsi < 45) pUp += 0.1;
        if (data.rsi > 55) pDown += 0.1;

        Signal breakout = breakoutStrategy.evaluate(data);

        if (breakout == Signal::BUY) pUp += 0.2;
        if (breakout == Signal::SELL) pDown += 0.2;

        //------------------------------------------------
        // NORMALIZE
        //------------------------------------------------

        double total = pUp + pDown;

        if (total > 0)
        {
            pUp /= total;
            pDown /= total;
        }

        //------------------------------------------------
        // SMOOTH
        //------------------------------------------------

        pUpEMA = 0.3 * pUp + 0.7 * pUpEMA;
        pDownEMA = 0.3 * pDown + 0.7 * pDownEMA;

        pUp = pUpEMA;
        pDown = pDownEMA;

        //------------------------------------------------
        // 🔥 STRONG EDGE ONLY
        //------------------------------------------------

        if (fabs(pUp - pDown) < 0.25)
        {
            std::cout << "[FILTER] No strong edge\n";
            return { Signal::NONE, 0 };
        }

        std::cout << "[PROB] UP=" << pUp << " DOWN=" << pDown << std::endl;

        //------------------------------------------------
        // ENTRY (STRICT)
        //------------------------------------------------

        Signal signal = Signal::NONE;
        double probability = 0;

        if (pUp > 0.70)
            signal = Signal::BUY;

        else if (pDown > 0.70)
            signal = Signal::SELL;

        //------------------------------------------------
        // 🔥 FINAL CONFIRMATION
        //------------------------------------------------

        if (signal == Signal::BUY && data.price < data.vwap)
            return { Signal::NONE, 0 };

        if (signal == Signal::SELL && data.price > data.vwap)
            return { Signal::NONE, 0 };

        //------------------------------------------------
        // RSI sanity
        //------------------------------------------------

        if (signal == Signal::BUY && data.rsi > 70)
            return { Signal::NONE, 0 };

        if (signal == Signal::SELL && data.rsi < 30)
            return { Signal::NONE, 0 };

        //------------------------------------------------
        // FINAL SIGNAL
        //------------------------------------------------

        if (signal != Signal::NONE)
        {
            probability = std::max(pUp, pDown);

            std::cout << "[TRADE] "
                << (signal == Signal::BUY ? "BUY" : "SELL")
                << " prob=" << probability << std::endl;

            barsSinceTrade = 0;
        }

        return { signal, probability };
    }
};
