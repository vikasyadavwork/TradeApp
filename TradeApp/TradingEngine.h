#pragma once

#include "GrowAPI.h"
#include "MarketDataParser.h"
#include "CandleBuilder.h"
#include "IndicatorEngine.h"
#include "StrategyEngine.h"
#include "OrderBookAnalyzer.h"
#include "VolumeSpikeDetector.h"
#include "TradeLogger.h"
#include "PositionManager.h"
#include "OpenAITradeAdvisor.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>
#include <chrono>

class TradingEngine
{
public:

    static constexpr int MAX_ORDER_UNITS = 10;
    static constexpr int MAX_TRADES_PER_DAY = 3;
    static constexpr double SIMULATED_STARTING_CAPITAL = 4000.0;
    static constexpr double MAX_CAPITAL_FRACTION = 0.90;
    static constexpr double RISK_PER_TRADE_FRACTION = 0.01;
    static constexpr double DAILY_LOSS_LIMIT = -200.0;
    static constexpr double ESTIMATED_COST_PER_SIDE = 0.0005;
    static constexpr double MIN_EXPECTED_NET_PROFIT = 5.0;

    struct TradingEngineConfig
    {
        CandleBuilder candleBuilder{ 1 };
        StrategyEngine strategy;
        PositionManager positionManager;
        TradeLogger logger;

        int logCounter = 0;

        double totalProfit = 0;
        int totalTrades = 0;

        int wins = 0;
        int losses = 0;

        double totalWin = 0;
        double totalLoss = 0;
        double totalCharges = 0;
        double grossProfit = 0;

        int aiReviews = 0;
        int aiApproved = 0;
        int aiRejected = 0;
        int aiFailures = 0;
        int userApproved = 0;
        int userDeclined = 0;

        double peakEquity = 0;
        double maxDrawdown = 0;
    };

    // =========================
    // SESSION FILTER
    // =========================
    static bool isTradingSession(int hour, int minute)
    {
        if (hour < 9 || hour > 15) return false;
        if (hour == 9 && minute < 20) return false;
        if (hour == 15 && minute > 10) return false;
        return true;
    }

    static int computeOrderUnits(
        double price,
        double atr,
        double simulatedEquity,
        double stopAtrMultiplier = 2.0)
    {
        if (!std::isfinite(price) || !std::isfinite(atr) ||
            !std::isfinite(simulatedEquity) || price <= 0.0 ||
            simulatedEquity <= 0.0 || stopAtrMultiplier <= 0.0)
            return 0;

        const double safeAtr = std::max(atr, 0.01);
        const double riskPerUnit = safeAtr * stopAtrMultiplier;
        const int unitsByCapital = static_cast<int>(
            std::floor(simulatedEquity * MAX_CAPITAL_FRACTION / price));
        const int unitsByRisk = static_cast<int>(
            std::floor(simulatedEquity * RISK_PER_TRADE_FRACTION /
                riskPerUnit));

        return std::max(0, std::min({
            MAX_ORDER_UNITS, unitsByCapital, unitsByRisk }));
    }

    // =========================
    // PROCESS TICK
    // =========================
    static void processTick(
        TradingEngineConfig& engine,
        GrowAPI& api,
        const std::string& symbol,
        const std::string& response,
        std::time_t timestamp,
        bool test = false)
    {
        if (response.empty())
        {
            std::cout << "[ERROR] Empty API response\n";
            return;
        }

        // ================= MARKET DATA =================

        MarketData data = MarketDataParser::parse(response);
        OrderBookAnalyzer::analyze(response, data);

        // ================= CANDLES =================

        auto& candles = engine.candleBuilder.getCandlesMutable();

        bool newCandle = engine.candleBuilder.update(data.price, timestamp);
        if (!newCandle) return;

        const Candle& last = candles.back();

        std::cout << "\n[" << symbol << "] [CANDLE] Close=" << last.close << "\n";

        if (candles.size() < 15)
        {
            std::cout << "[INFO] Warming indicators (" << candles.size() << "/15)\n";
            return;
        }

        // ================= CLOSE SERIES =================

        std::vector<double> closes;
        closes.reserve(candles.size());

        for (const auto& c : candles)
            closes.push_back(c.close);

        data.price = closes.back();

        // ================= INDICATORS =================

        data.rsi = IndicatorEngine::calculateRSI(closes, 14);
        data.support = IndicatorEngine::calculateSupport(closes);
        data.resistance = IndicatorEngine::calculateResistance(closes);
        data.volumeSpike = VolumeSpikeDetector::isSpike(candles);
        data.atr = IndicatorEngine::computeATR(candles);
        data.ema50 = IndicatorEngine::calculateEMA(closes, 50);
        data.adx = IndicatorEngine::calculateADX(candles);
        data.weeklyAverage = data.vwap;

        std::cout << "[IND] "
            << "RSI=" << data.rsi
            << " VWAP=" << data.vwap
            << " SUP=" << data.support
            << " RES=" << data.resistance
            << " ATR=" << data.atr
            << " EMA50=" << data.ema50
            << " ADX=" << data.adx
            << " VOL_SPIKE=" << data.volumeSpike
            << std::endl;

        // ================= ORDERBOOK =================

        double imbalance =
            data.buyPressure / (data.sellPressure > 0 ? data.sellPressure : 1);

        std::cout << "[BOOK] "
            << "Buy=" << data.buyPressure
            << " Sell=" << data.sellPressure
            << " Imb=" << imbalance
            << std::endl;

        // ================= TIME =================

        tm localTime{};
        localtime_s(&localTime, &timestamp);

        int hour = localTime.tm_hour;
        int minute = localTime.tm_min;

        std::cout << "[TIME] " << hour << ":" << minute << std::endl;

        // ================= LOG EVERYTHING =================

        engine.logger.logCandle(data.price, data.rsi, data.vwap);

        engine.logger.logIndicators(
            data.price,
            data.rsi,
            data.vwap,
            data.support,
            data.resistance,
            data.atr,
            data.ema50,
            data.adx,
            data.volumeSpike
        );

        engine.logger.logOrderBook(
            data.buyPressure,
            data.sellPressure,
            imbalance
        );

        // Always manage an open position before blocking new entries.
        Trade closedTrade;
        if (engine.positionManager.update(data.price, data.atr, closedTrade))
        {
            if (!test) api.placeOrder(symbol,
                static_cast<int>(closedTrade.size),
                closedTrade.isLong ? "SELL" : "BUY");

            double gross = closedTrade.profit();
            double charges = (closedTrade.entry + closedTrade.exit) *
                closedTrade.size * ESTIMATED_COST_PER_SIDE;
            double profit = gross - charges;

            engine.grossProfit += gross;
            engine.totalCharges += charges;
            engine.totalProfit += profit;
            engine.totalTrades++;

            if (profit > 0) { engine.wins++; engine.totalWin += profit; }
            else { engine.losses++; engine.totalLoss += std::abs(profit); }

            engine.logger.logTrade(closedTrade.entry, closedTrade.exit,
                profit, closedTrade.isLong ? "LONG" : "SHORT");
            std::cout << "[TRADE CLOSED] gross=" << gross
                << " charges=" << charges << " net=" << profit
                << " totalNet=" << engine.totalProfit << std::endl;

            // Never close and reopen on the same candle.
            return;
        }

        // ================= ENTRY FILTERS =================

        if (!isTradingSession(hour, minute))
        {
            std::cout << "[FILTER] Outside trading session\n";
            return;
        }

        if (engine.totalTrades >= MAX_TRADES_PER_DAY)
        {
            std::cout << "[FILTER] Max trades reached\n";
            return;
        }

        if (engine.totalProfit <= DAILY_LOSS_LIMIT)
        {
            std::cout << "[FILTER] Daily loss limit hit\n";
            return;
        }

        if (engine.positionManager.position != Position::FLAT)
            return;

        // ================= STRATEGY =================

        SignalResult result =
            engine.strategy.evaluate(data, hour, minute);

        Signal signal = result.signal;
        double probability = result.probability;

        std::cout << "[SIGNAL] "
            << (signal == Signal::BUY ? "BUY" :
                signal == Signal::SELL ? "SELL" : "NONE")
            << " Prob=" << probability
            << std::endl;

        // LOG SIGNAL
        engine.logger.logSignal(
            signal == Signal::BUY ? "BUY" :
            signal == Signal::SELL ? "SELL" : "NONE",
            data.price,
            probability
        );

        // ================= POSITION =================

        std::cout << "[POSITION] "
            << (engine.positionManager.position == Position::FLAT
                ? "FLAT"
                : engine.positionManager.position == Position::LONG
                ? "LONG"
                : "SHORT")
            << std::endl;

        // ================= ENTRY =================

        const double simulatedEquity = std::max(
            0.0, SIMULATED_STARTING_CAPITAL + engine.totalProfit);
        const int orderUnits = computeOrderUnits(
            data.price, data.atr, simulatedEquity,
            engine.positionManager.atrMultiplierSL);
        if (signal != Signal::NONE && orderUnits < 1)
        {
            std::cout << "[FILTER] Position does not fit capital/risk limits\n";
            return;
        }

        double expectedGross = data.atr * 3.0 * orderUnits;
        double expectedCharges = data.price * 2.0 * orderUnits *
            ESTIMATED_COST_PER_SIDE;
        if (signal != Signal::NONE &&
            expectedGross - expectedCharges < MIN_EXPECTED_NET_PROFIT)
        {
            std::cout << "[FILTER] Expected move does not cover charges\n";
            return;
        }

        // Every strong signal must pass a structured OpenAI review, local
        // stop/target validation, and explicit user approval. Any failure is
        // fail-closed and cannot open even a simulated position.
        if (signal != Signal::NONE)
        {
            const double safeAtr = std::max(data.atr, 0.01);

            AITradeReviewRequest request;
            request.symbol = symbol;
            request.signal = signal;
            request.probability = probability;
            request.entryPrice = data.price;
            request.stopLoss = signal == Signal::BUY
                ? data.price - safeAtr * engine.positionManager.atrMultiplierSL
                : data.price + safeAtr * engine.positionManager.atrMultiplierSL;
            request.targetPrice = signal == Signal::BUY
                ? data.price + safeAtr * engine.positionManager.atrMultiplierTP
                : data.price - safeAtr * engine.positionManager.atrMultiplierTP;
            request.quantity = orderUnits;
            request.simulatedEquity = simulatedEquity;
            request.estimatedCharges = expectedCharges;
            request.market = data;

            const size_t historyStart = closes.size() > 60
                ? closes.size() - 60 : 0;
            request.recentCloses.assign(
                closes.begin() + historyStart, closes.end());

            engine.aiReviews++;
            std::cout << "[AI] Requesting high-reasoning review for "
                << (signal == Signal::BUY ? "BUY" : "SELL")
                << " signal (simulation only)\n";

            const AITradeReviewResult review =
                OpenAITradeAdvisor::analyze(request);

            if (!review.apiSucceeded)
            {
                engine.aiFailures++;
                std::cout << "[AI BLOCKED] " << review.error << std::endl;
                OpenAITradeAdvisor::requestSimulationApproval(request, review);
                return;
            }

            std::cout << "[AI] decision=" << review.decision
                << " confidence=" << review.confidence
                << " risk=" << review.riskLevel
                << " summary=" << review.summary << std::endl;

            if (review.decision != "APPROVE_SIMULATION")
            {
                engine.aiRejected++;
                OpenAITradeAdvisor::requestSimulationApproval(request, review);
                return;
            }

            engine.aiApproved++;
            if (!OpenAITradeAdvisor::requestSimulationApproval(request, review))
            {
                engine.userDeclined++;
                std::cout << "[SIMULATION] User declined the proposed entry\n";
                return;
            }

            engine.userApproved++;
            std::cout << "[SIMULATION] User approved entry with stop="
                << request.stopLoss << " target=" << request.targetPrice
                << std::endl;
        }

        if (signal == Signal::BUY &&
            engine.positionManager.position == Position::FLAT)
        {
            engine.positionManager.openLong(data.price, data.atr, probability);
            engine.positionManager.currentSize = orderUnits;

            if (!test)
                api.placeOrder(symbol, orderUnits, "BUY");

            std::cout << "[" << symbol << "] BUY " << orderUnits
                << " @ " << data.price << "\n";
        }
        else if (signal == Signal::SELL &&
            engine.positionManager.position == Position::FLAT)
        {
            engine.positionManager.openShort(data.price, data.atr, probability);
            engine.positionManager.currentSize = orderUnits;

            if (!test)
                api.placeOrder(symbol, orderUnits, "SELL");

            std::cout << "[" << symbol << "] SHORT " << orderUnits
                << " @ " << data.price << "\n";
        }

        // ================= SAVE =================

        engine.logCounter++;

        if (engine.logCounter % 50 == 0)
        {
            std::string filename = "trading_log_" + symbol + ".json";
            engine.logger.save(filename);

            std::cout << "[LOGGER] Saved " << filename << "\n";
        }
    }
};
