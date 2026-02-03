#include "OrderBookAnalyzer.h"
#include "json.hpp"

using json = nlohmann::json;

void OrderBookAnalyzer::analyze(const std::string& response, MarketData& data)
{
    json j = json::parse(response);

    auto buyLevels = j["payload"]["depth"]["buy"];
    auto sellLevels = j["payload"]["depth"]["sell"];

    double buyVolume = 0;
    double sellVolume = 0;

    for (const auto& level : buyLevels)
        buyVolume += level["quantity"].get<double>();

    for (const auto& level : sellLevels)
        sellVolume += level["quantity"].get<double>();

    data.buyPressure = buyVolume;
    data.sellPressure = sellVolume;
}