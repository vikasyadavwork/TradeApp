#include "GrowAPI.h"
#include "MultiSymbolTradingEngine.h"
#include "Backtester.h"
#include "OpenAITradeAdvisor.h"
#include "MarketDataParser.h"
#include <algorithm>
#include <cmath>
#include <thread>
#include <chrono>
#include <vector>
#include <iostream>
#include <cstdlib>
#include <string>

namespace
{
    int environmentInteger(const char* name, int fallback, int minimum, int maximum)
    {
        char* buffer = nullptr;
        size_t length = 0;
        _dupenv_s(&buffer, &length, name);
        if (!buffer || length <= 1)
        {
            std::free(buffer);
            return fallback;
        }

        char* end = nullptr;
        const long parsed = std::strtol(buffer, &end, 10);
        const bool valid = end && *end == '\0' && parsed >= minimum &&
            parsed <= maximum;
        std::free(buffer);
        return valid ? static_cast<int>(parsed) : fallback;
    }

    bool isMorningScanWindow(std::time_t timestamp)
    {
        tm localTime{};
        localtime_s(&localTime, &timestamp);
        const int cutoffHour = environmentInteger(
            "MORNING_SCAN_HOUR", 9, 9, 11);
        const int cutoffMinute = environmentInteger(
            "MORNING_SCAN_MINUTE", 45, 0, 59);
        const int nowMinutes = localTime.tm_hour * 60 + localTime.tm_min;
        const int cutoffMinutes = cutoffHour * 60 + cutoffMinute;
        return nowMinutes >= cutoffMinutes && nowMinutes < 11 * 60 + 30;
    }

    MorningScanResult runMorningScan(GrowAPI& api)
    {
        const std::vector<std::string> watchlist = {
            "RELIANCE", "HDFCBANK", "ICICIBANK", "INFY",
            "TCS", "SBIN", "BHARTIARTL", "LT"
        };

        std::vector<MorningStockSnapshot> snapshots;
        snapshots.reserve(watchlist.size());

        std::cout << "[MORNING SCAN] Fetching one NSE quote for each of "
            << watchlist.size() << " liquid watchlist symbols\n";
        for (const auto& symbol : watchlist)
        {
            try
            {
                const std::string response = api.getQuote("NSE", "CASH", symbol);
                const MarketData data = MarketDataParser::parse(response);
                if (data.price <= 0.0 || data.previousClose <= 0.0)
                {
                    std::cout << "[MORNING SCAN] Invalid quote: " << symbol << "\n";
                    continue;
                }

                MorningStockSnapshot snapshot;
                snapshot.symbol = symbol;
                snapshot.price = data.price;
                snapshot.open = data.open;
                snapshot.previousClose = data.previousClose;
                snapshot.dayHigh = data.dayHigh;
                snapshot.dayLow = data.dayLow;
                snapshot.vwap = data.vwap;
                snapshot.volume = data.volume;
                snapshot.buyPressure = data.buyPressure;
                snapshot.sellPressure = data.sellPressure;
                snapshot.changePercent = data.changePercent;

                const double range = std::max(
                    data.dayHigh - data.dayLow, data.price * 0.01);
                const double atrProxy = std::max(range * 0.5, 0.01);
                snapshot.affordableUnits = TradingEngine::computeOrderUnits(
                    data.price, atrProxy,
                    TradingEngine::SIMULATED_STARTING_CAPITAL);
                snapshots.push_back(snapshot);
                std::cout << "[MORNING QUOTE] " << symbol
                    << " price=" << data.price
                    << " change=" << data.changePercent << "%"
                    << " affordableUnits=" << snapshot.affordableUnits << "\n";
            }
            catch (const std::exception& error)
            {
                std::cout << "[MORNING SCAN] " << symbol << ": "
                    << error.what() << "\n";
            }
        }

        std::cout << "[MORNING SCAN] Valid quotes=" << snapshots.size()
            << ". Requesting OpenAI research...\n" << std::flush;
        return OpenAITradeAdvisor::analyzeMorningScan(snapshots);
    }

    void printMorningScanResult(const MorningScanResult& scan)
    {
        if (!scan.apiSucceeded)
        {
            std::cout << "[MORNING RESULT] NO_TRADE error=" << scan.error
                << "\n";
            return;
        }

        std::cout << "[MORNING RESULT] signal=" << scan.signal
            << " symbol=" << (scan.symbol.empty() ? "NONE" : scan.symbol)
            << " outlook=" << scan.outlook
            << " confidence=" << scan.confidence
            << " quality=" << scan.researchQuality
            << "\n[MORNING SUMMARY] " << scan.summary << "\n";
        for (const auto& source : scan.sourceUrls)
            std::cout << "[MORNING SOURCE] " << source << "\n";
    }
}

void testHistoricalAPI(GrowAPI& api)
{
    std::string exchange = "NSE";
    std::string segment = "CASH";

    // Example symbol
    std::string symbol = "RELIANCE";

    std::string start = "2025-03-10T09:15:00+05:30";
    std::string end = "2025-03-10T10:30:00+05:30";

    std::string interval = "ONE_MINUTE";

    std::string response =
        api.getHistoricalCandles(
            exchange,
            segment,
            symbol,
            start,
            end,
            interval);

    if (response.empty())
    {
        std::cout << "[ERROR] Empty historical response\n";
        return;
    }

    std::cout << "[TEST SUCCESS]\n";
}

int main(int argc, char* argv[])
{
    if (argc == 2 && std::string(argv[1]) == "--verify-simulation-lock")
    {
        GrowAPI normalSafetyCheck("", false);
        GrowAPI accidentalLiveRequest("", true);
        const std::string normalResult =
            normalSafetyCheck.placeOrder("SAFETY_TEST", 1, "BUY");
        const std::string accidentalResult =
            accidentalLiveRequest.placeOrder("SAFETY_TEST", 1, "SELL");
        const bool blocked =
            normalResult.find("SIMULATION") != std::string::npos &&
            accidentalResult.find("SIMULATION") != std::string::npos;
        std::cout << (blocked ? "[PASS] No order HTTP request was made.\n"
            : "[FAIL] Simulation lock did not block the order.\n");
        return blocked ? 0 : 1;
    }

    if (argc == 2 && std::string(argv[1]) == "--verify-ai-integration")
    {
        std::string message;
        const bool advisorPassed = OpenAITradeAdvisor::runSelfTest(message);
        std::string morningMessage;
        const bool morningPassed =
            OpenAITradeAdvisor::runMorningScanSelfTest(morningMessage);
        const bool sizingPassed =
            TradingEngine::computeOrderUnits(1000.0, 10.0, 4000.0) == 2 &&
            TradingEngine::computeOrderUnits(5000.0, 10.0, 4000.0) == 0 &&
            TradingEngine::computeOrderUnits(1000.0, 30.0, 4000.0) == 0;
        const MarketData parsedQuote = MarketDataParser::parse(
            R"({"status":"SUCCESS","payload":{"last_price":101.0,"average_price":100.5,"volume":10000,"day_change_perc":1.0,"total_buy_quantity":5000,"total_sell_quantity":4000,"ohlc":{"open":99.5,"high":102.0,"low":98.5,"close":100.0}}})");
        const bool quoteParsingPassed =
            std::abs(parsedQuote.price - 101.0) < 0.001 &&
            std::abs(parsedQuote.previousClose - 100.0) < 0.001 &&
            std::abs(parsedQuote.changePercent - 1.0) < 0.001 &&
            std::abs(parsedQuote.dayHigh - 102.0) < 0.001;
        const bool passed = advisorPassed && morningPassed && sizingPassed &&
            quoteParsingPassed;
        std::cout << (passed ? "[PASS] " : "[FAIL] ") << message
            << " Capital/risk sizing "
            << (sizingPassed ? "passed." : "failed.") << " "
            << morningMessage << " Quote parsing "
            << (quoteParsingPassed ? "passed." : "failed.") << "\n";
        return passed ? 0 : 1;
    }

    int durationSeconds = 300;
    if (argc == 3 && std::string(argv[1]) == "--duration-seconds")
        durationSeconds = std::max(1, std::stoi(argv[2]));

    char* tokenBuffer = nullptr;
    size_t tokenLength = 0;
    _dupenv_s(&tokenBuffer, &tokenLength, "GROWW_ACCESS_TOKEN");
    if (!tokenBuffer || tokenLength <= 1)
    {
        std::free(tokenBuffer);
        std::cerr << "Set GROWW_ACCESS_TOKEN before starting the simulation.\n";
        return 2;
    }
    std::string token(tokenBuffer);
    std::free(tokenBuffer);

    // Simulation mode is explicit. Order requests are blocked inside GrowAPI.
    GrowAPI api(token, false);

    if (OpenAITradeAdvisor::isConfigured())
    {
        std::cout << "[AI] Strong signals use the OpenAI Responses API. "
            "Audio notifications are AI-generated.\n";
    }
    else
    {
        std::cout << "[AI] OPENAI_API_KEY is not set. Strong signals will "
            "fail closed without opening simulated positions.\n";
    }

    if (argc == 2 && std::string(argv[1]) == "--morning-scan-now")
    {
        try
        {
            const MorningScanResult scan = runMorningScan(api);
            printMorningScanResult(scan);
            OpenAITradeAdvisor::notifyMorningScan(scan);
            return scan.apiSucceeded ? 0 : 4;
        }
        catch (const std::exception& error)
        {
            std::cerr << "[MORNING FATAL] " << error.what() << "\n";
            return 5;
        }
        catch (...)
        {
            std::cerr << "[MORNING FATAL] Unknown failure\n";
            return 5;
        }
    }


    // ===== ENGINE =====

    MultiSymbolTradingEngine engine;

    // ===== SYMBOL LIST =====

    std::vector<std::string> symbols =
    {
        "CYIENTDLM"
    };

    auto deadline = std::chrono::steady_clock::now() +
        std::chrono::seconds(durationSeconds);
    bool morningScanHandled = false;
    std::cout << "[SIMULATION] GET-only quote replay for "
        << durationSeconds << " seconds\n";

    while (std::chrono::steady_clock::now() < deadline)
    {
        for (const auto& symbol : symbols)
        {
            try
            {
                std::string response =
                    api.getQuote("BSE", "CASH", symbol);

                if (response.empty())
                {
                    std::cout << "[WARN] Empty response for "
                        << symbol << std::endl;
                    continue;
                }

                std::time_t now =
                    std::time(nullptr);

                engine.processTick(
                    api,
                    symbol,
                    response,
                    now
                );
            }
            catch (const std::exception& e)
            {
                std::cout << "[ERROR] "
                    << symbol << " "
                    << e.what() << std::endl;

                const std::string message = e.what();
                if (message.find("HTTP 401") != std::string::npos ||
                    message.find("HTTP 403") != std::string::npos)
                {
                    std::cerr << "[STOP] Groww rejected market-data access. "
                        "Check the API subscription/token permissions.\n";
                    return 3;
                }
            }
        }

        const std::time_t scanTime = std::time(nullptr);
        if (!morningScanHandled && isMorningScanWindow(scanTime))
        {
            morningScanHandled = true;
            if (engine.hasStartedAnyTrade())
            {
                std::cout << "[MORNING SCAN] Skipped because a simulated trade "
                    "already started\n";
            }
            else
            {
                const MorningScanResult scan = runMorningScan(api);
                printMorningScanResult(scan);
                OpenAITradeAdvisor::notifyMorningScan(scan);
            }
        }

        std::this_thread::sleep_for(
            std::chrono::seconds(2));
    }

    for (const auto& symbol : symbols)
    {
        const auto* stats = engine.getStats(symbol);
        if (!stats) continue;
        std::cout << "[SUMMARY] symbol=" << symbol
            << " trades=" << stats->totalTrades
            << " wins=" << stats->wins
            << " losses=" << stats->losses
            << " gross=" << stats->grossProfit
            << " estimatedCharges=" << stats->totalCharges
            << " net=" << stats->totalProfit
            << " aiReviews=" << stats->aiReviews
            << " aiApproved=" << stats->aiApproved
            << " aiRejected=" << stats->aiRejected
            << " aiFailures=" << stats->aiFailures
            << " userApproved=" << stats->userApproved
            << " userDeclined=" << stats->userDeclined
            << std::endl;
    }

    return 0;
}
