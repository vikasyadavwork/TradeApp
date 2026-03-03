#pragma once

#include "MarketData.h"
#include "Strategy.h"

#include <string>
#include <vector>

struct AITradeReviewRequest
{
    std::string symbol;
    Signal signal = Signal::NONE;
    double probability = 0.0;
    double entryPrice = 0.0;
    double stopLoss = 0.0;
    double targetPrice = 0.0;
    int quantity = 0;
    double simulatedEquity = 0.0;
    double estimatedCharges = 0.0;
    MarketData market{};
    std::vector<double> recentCloses;
};

struct AITradeReviewResult
{
    bool apiSucceeded = false;
    std::string decision = "WAIT";
    std::string riskLevel = "HIGH";
    double confidence = 0.0;
    std::string summary;
    std::vector<std::string> risks;
    std::string audioMessage;
    std::string error;
};

struct MorningStockSnapshot
{
    std::string symbol;
    double price = 0.0;
    double open = 0.0;
    double previousClose = 0.0;
    double dayHigh = 0.0;
    double dayLow = 0.0;
    double vwap = 0.0;
    double volume = 0.0;
    double buyPressure = 0.0;
    double sellPressure = 0.0;
    double changePercent = 0.0;
    int affordableUnits = 0;
};

struct MorningScanResult
{
    bool apiSucceeded = false;
    std::string symbol;
    std::string signal = "NO_TRADE";
    std::string outlook = "MIXED";
    std::string researchQuality = "INSUFFICIENT";
    double confidence = 0.0;
    double entryReference = 0.0;
    double indicativeStop = 0.0;
    double indicativeTarget = 0.0;
    std::string summary;
    std::vector<std::string> reasons;
    std::vector<std::string> risks;
    std::vector<std::string> sourceUrls;
    std::string audioMessage;
    std::string error;
};

class OpenAITradeAdvisor
{
public:
    static bool isConfigured();
    static AITradeReviewResult analyze(const AITradeReviewRequest& request);

    static MorningScanResult analyzeMorningScan(
        const std::vector<MorningStockSnapshot>& snapshots);

    static void notifyMorningScan(const MorningScanResult& result);

    // Returns true only when an approved AI review is also accepted by the
    // user in the simulation confirmation dialog.
    static bool requestSimulationApproval(
        const AITradeReviewRequest& request,
        const AITradeReviewResult& review);

    static bool validateProtectiveLevels(
        Signal signal,
        double entryPrice,
        double stopLoss,
        double targetPrice,
        double minimumRewardRisk = 1.25);

    static bool runSelfTest(std::string& message);
    static bool runMorningScanSelfTest(std::string& message);
};
