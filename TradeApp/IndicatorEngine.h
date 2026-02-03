#pragma once
#include <vector>
#include "Candle.h"
#include "json.hpp"
#include <iostream>
#include <deque>


class IndicatorEngine
{
public:
    static std::deque<double> atrWindow;
    static double calculateRSI(const std::vector<double>& prices, int period)
    {
        if (prices.size() <= period)
            return 50;

        double gain = 0;
        double loss = 0;

        const size_t start = prices.size() -
            static_cast<size_t>(period) - 1;
        for (size_t i = start; i + 1 < prices.size(); ++i)
        {
            double change = prices[i + 1] - prices[i];

            if (change > 0)
                gain += change;
            else
                loss -= change;
        }

        if (loss == 0)
            return 100;

        double rs = gain / loss;

        return 100 - (100 / (1 + rs));
    }

    static double calculateSupport(const std::vector<double>& prices)
    {
        double minPrice = prices.back();

        for (double p : prices)
            if (p < minPrice)
                minPrice = p;

        return minPrice;
    }

    static double calculateADX(const std::vector<Candle>& candles, int period = 14)
    {
        if (candles.size() < period + 1)
            return 0;

        std::vector<double> dxValues;

        for (size_t i = candles.size() - period; i < candles.size(); i++)
        {
            const auto& curr = candles[i];
            const auto& prev = candles[i - 1];

            double upMove = curr.high - prev.high;
            double downMove = prev.low - curr.low;

            double plusDM = (upMove > downMove && upMove > 0) ? upMove : 0;
            double minusDM = (downMove > upMove && downMove > 0) ? downMove : 0;

            double tr = std::max({
                curr.high - curr.low,
                fabs(curr.high - prev.close),
                fabs(curr.low - prev.close)
                });

            if (tr == 0)
                continue;

            double plusDI = 100 * (plusDM / tr);
            double minusDI = 100 * (minusDM / tr);

            double dx =
                100 * fabs(plusDI - minusDI) /
                (plusDI + minusDI + 1e-6);

            dxValues.push_back(dx);
        }

        double sum = 0;
        for (double d : dxValues)
            sum += d;

        if (dxValues.empty())
            return 0;

        return sum / dxValues.size();
    }

    static double calculateResistance(const std::vector<double>& prices)
    {
        double maxPrice = prices.back();

        for (double p : prices)
            if (p > maxPrice)
                maxPrice = p;

        return maxPrice;
    }

    static double calculateVWAP(const std::vector<Candle>& candles)
    {
        double pvSum = 0;
        double volumeSum = 0;

        for (const auto& c : candles)
        {
            double typicalPrice =
                (c.high + c.low + c.close) / 3.0;

            pvSum += typicalPrice * c.volume;
            volumeSum += c.volume;
        }

        if (volumeSum == 0)
            return candles.back().close;

        return pvSum / volumeSum;
    }

    static double calculateAverage(
        const std::vector<double>& prices)
    {
        double sum = 0;

        for (double p : prices)
            sum += p;

        return sum / prices.size();
    }

    static double computeATR(const std::vector<Candle>& candles, int period = 14)
    {
        if (candles.size() < period + 1)
            return 0;

        double sumTR = 0;

        // Calculate True Range for last N candles
        for (size_t i = candles.size() - period; i < candles.size(); ++i)
        {
            const Candle& curr = candles[i];
            const Candle& prev = candles[i - 1];

            double hl = curr.high - curr.low;
            double hc = fabs(curr.high - prev.close);
            double lc = fabs(curr.low - prev.close);

            double tr = std::max({ hl, hc, lc });

            sumTR += tr;
        }

        return sumTR / period;
    }

    static double calculateWeeklyAverage(const std::string& response)
    {
        using json = nlohmann::json;

        try
        {
            json j = json::parse(response);

            auto candles = j["payload"]["candles"];

            if (!candles.is_array() || candles.empty())
                return 0;

            double sum = 0;
            int count = 0;

            for (const auto& c : candles)
            {
                double close = c[4].get<double>();
                sum += close;
                count++;
            }

            return sum / count;
        }
        catch (const std::exception& e)
        {
            std::cout << "[JSON ERROR] " << e.what() << std::endl;
            return 0;
        }
    }

    static double calculateEMA(const std::vector<double>& prices, int period)
    {
        if (prices.size() < period)
            return prices.back();

        double multiplier = 2.0 / (period + 1);
        double ema = prices[prices.size() - period];

        for (size_t i = prices.size() - period + 1; i < prices.size(); i++)
            ema = (prices[i] - ema) * multiplier + ema;

        return ema;
    }
};
