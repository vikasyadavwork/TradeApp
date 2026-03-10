#pragma once

#include <unordered_map>
#include <string>
#include <ctime>

#include "TradingEngine.h"
#include "GrowAPI.h"

class MultiSymbolTradingEngine
{
private:

    std::unordered_map<
        std::string,
        TradingEngine::TradingEngineConfig
    > engines;

public:

    bool hasStartedAnyTrade() const
    {
        for (const auto& item : engines)
        {
            const auto& engine = item.second;
            if (engine.positionManager.position != Position::FLAT ||
                engine.totalTrades > 0 || engine.userApproved > 0)
                return true;
        }
        return false;
    }

    const TradingEngine::TradingEngineConfig* getStats(
        const std::string& symbol) const
    {
        auto it = engines.find(symbol);
        return it == engines.end() ? nullptr : &it->second;
    }

    void processTick(
        GrowAPI& api,
        const std::string& symbol,
        const std::string& response,
        std::time_t timestamp)
    {
        // Get engine instance for this symbol
        auto& engine = engines[symbol];

        // Forward tick to single-symbol engine
        TradingEngine::processTick(
            engine,
            api,
            symbol,
            response,
            timestamp,
            true
        );
    }
};
