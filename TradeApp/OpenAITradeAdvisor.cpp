#include "OpenAITradeAdvisor.h"
#include "json.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <system_error>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "user32.lib")

using json = nlohmann::json;

namespace
{
    struct InternetHandle
    {
        HINTERNET value = nullptr;

        InternetHandle() = default;
        explicit InternetHandle(HINTERNET handle) : value(handle) {}
        ~InternetHandle() { if (value) WinHttpCloseHandle(value); }

        InternetHandle(const InternetHandle&) = delete;
        InternetHandle& operator=(const InternetHandle&) = delete;
    };

    struct HttpResult
    {
        DWORD statusCode = 0;
        std::string body;
        std::string error;
    };

    std::string environmentValue(const char* name)
    {
        char* buffer = nullptr;
        size_t length = 0;
        _dupenv_s(&buffer, &length, name);
        if (!buffer || length <= 1)
        {
            std::free(buffer);
            return {};
        }

        std::string value(buffer);
        std::free(buffer);
        return value;
    }

    std::wstring widen(const std::string& value)
    {
        if (value.empty()) return {};
        const int count = MultiByteToWideChar(
            CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
            nullptr, 0);
        if (count <= 0) return {};

        std::wstring result(static_cast<size_t>(count), L'\0');
        MultiByteToWideChar(
            CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
            result.data(), count);
        return result;
    }

    std::string narrow(const std::wstring& value)
    {
        if (value.empty()) return {};
        const int count = WideCharToMultiByte(
            CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
            nullptr, 0, nullptr, nullptr);
        if (count <= 0) return {};

        std::string result(static_cast<size_t>(count), '\0');
        WideCharToMultiByte(
            CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
            result.data(), count, nullptr, nullptr);
        return result;
    }

    std::string lastErrorText(const char* operation)
    {
        return std::string(operation) + " failed (Windows error " +
            std::to_string(GetLastError()) + ")";
    }

    HttpResult postOpenAI(
        const std::wstring& path,
        const std::string& apiKey,
        const std::string& body)
    {
        HttpResult result;

        InternetHandle session(WinHttpOpen(
            L"TradeApp-Simulation/1.0",
            WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0));
        if (!session.value)
        {
            result.error = lastErrorText("WinHttpOpen");
            return result;
        }

        WinHttpSetTimeouts(session.value, 10000, 10000, 15000, 180000);

        InternetHandle connection(WinHttpConnect(
            session.value, L"api.openai.com", INTERNET_DEFAULT_HTTPS_PORT, 0));
        if (!connection.value)
        {
            result.error = lastErrorText("WinHttpConnect");
            return result;
        }

        InternetHandle request(WinHttpOpenRequest(
            connection.value,
            L"POST",
            path.c_str(),
            nullptr,
            WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES,
            WINHTTP_FLAG_SECURE));
        if (!request.value)
        {
            result.error = lastErrorText("WinHttpOpenRequest");
            return result;
        }

        const std::wstring headers =
            L"Content-Type: application/json\r\nAuthorization: Bearer " +
            widen(apiKey) + L"\r\n";

        if (!WinHttpSendRequest(
            request.value,
            headers.c_str(),
            static_cast<DWORD>(-1L),
            const_cast<char*>(body.data()),
            static_cast<DWORD>(body.size()),
            static_cast<DWORD>(body.size()),
            0))
        {
            result.error = lastErrorText("WinHttpSendRequest");
            return result;
        }

        if (!WinHttpReceiveResponse(request.value, nullptr))
        {
            result.error = lastErrorText("WinHttpReceiveResponse");
            return result;
        }

        DWORD statusSize = sizeof(result.statusCode);
        if (!WinHttpQueryHeaders(
            request.value,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &result.statusCode,
            &statusSize,
            WINHTTP_NO_HEADER_INDEX))
        {
            result.error = lastErrorText("WinHttpQueryHeaders");
            return result;
        }

        while (true)
        {
            DWORD available = 0;
            if (!WinHttpQueryDataAvailable(request.value, &available))
            {
                result.error = lastErrorText("WinHttpQueryDataAvailable");
                return result;
            }
            if (available == 0) break;

            std::string chunk(static_cast<size_t>(available), '\0');
            DWORD received = 0;
            if (!WinHttpReadData(
                request.value, chunk.data(), available, &received))
            {
                result.error = lastErrorText("WinHttpReadData");
                return result;
            }
            result.body.append(chunk.data(), received);
        }

        return result;
    }

    std::string safeApiError(const HttpResult& response)
    {
        if (!response.error.empty()) return response.error;

        try
        {
            const json parsed = json::parse(response.body);
            std::string message = parsed.value("error", json::object())
                .value("message", "OpenAI API request failed");
            if (message.size() > 300) message.resize(300);
            return "OpenAI API HTTP " + std::to_string(response.statusCode) +
                ": " + message;
        }
        catch (...)
        {
            return "OpenAI API HTTP " + std::to_string(response.statusCode);
        }
    }

    std::string responseOutputText(const json& response)
    {
        if (!response.contains("output") || !response["output"].is_array())
            return {};

        for (const auto& item : response["output"])
        {
            if (!item.contains("content") || !item["content"].is_array())
                continue;

            for (const auto& content : item["content"])
            {
                if (content.value("type", "") == "output_text")
                    return content.value("text", "");
            }
        }
        return {};
    }

    std::string sideName(Signal signal)
    {
        return signal == Signal::BUY ? "BUY" :
            signal == Signal::SELL ? "SELL" : "NONE";
    }

    std::string trimForSpeech(std::string value)
    {
        constexpr size_t maximum = 360;
        if (value.size() > maximum)
            value = value.substr(0, maximum - 3) + "...";
        return value;
    }

    bool speechEnabled()
    {
        const std::string value = environmentValue("OPENAI_TTS_ENABLED");
        return value.empty() || (value != "0" && value != "false" && value != "FALSE");
    }

    bool speakText(const std::string& message)
    {
        if (!speechEnabled()) return false;

        const std::string apiKey = environmentValue("OPENAI_API_KEY");
        if (apiKey.empty()) return false;

        std::string voice = environmentValue("OPENAI_TTS_VOICE");
        if (voice.empty()) voice = "cedar";

        json body = {
            {"model", "gpt-4o-mini-tts"},
            {"voice", voice},
            {"input", trimForSpeech(message)},
            {"instructions", "Speak clearly, calmly, and briefly as a trading simulation alert."},
            {"response_format", "wav"}
        };

        const HttpResult response = postOpenAI(
            L"/v1/audio/speech", apiKey, body.dump());
        if (response.statusCode < 200 || response.statusCode >= 300 ||
            response.body.empty())
            return false;

        std::error_code error;
        const std::filesystem::path directory =
            std::filesystem::temp_directory_path(error) / "TradeApp";
        if (error) return false;
        std::filesystem::create_directories(directory, error);
        if (error) return false;

        const std::filesystem::path audioFile = directory / "trade_alert.wav";
        std::ofstream output(audioFile, std::ios::binary | std::ios::trunc);
        if (!output) return false;
        output.write(response.body.data(),
            static_cast<std::streamsize>(response.body.size()));
        output.close();

        return PlaySoundW(
            audioFile.c_str(), nullptr,
            SND_FILENAME | SND_ASYNC | SND_NODEFAULT) != FALSE;
    }

    bool speakReview(const AITradeReviewRequest& request,
        const AITradeReviewResult& review)
    {
        std::string message = review.audioMessage;
        if (message.empty())
        {
            message = sideName(request.signal) + " simulation signal for " +
                request.symbol + ". AI decision: " + review.decision + ". " +
                review.summary;
        }
        return speakText(message);
    }

    bool isAllowedSourceUrl(const std::string& url)
    {
        if (!url.starts_with("https://")) return false;
        return url.find("nseindia.com") != std::string::npos ||
            url.find("bseindia.com") != std::string::npos ||
            url.find("sebi.gov.in") != std::string::npos ||
            url.find("reuters.com") != std::string::npos;
    }

    void collectSourceUrls(const json& node, std::vector<std::string>& urls)
    {
        if (node.is_object())
        {
            auto url = node.find("url");
            if (url != node.end() && url->is_string())
            {
                const std::string value = url->get<std::string>();
                if (isAllowedSourceUrl(value) &&
                    std::find(urls.begin(), urls.end(), value) == urls.end() &&
                    urls.size() < 6)
                    urls.push_back(value);
            }
            for (const auto& item : node.items())
                collectSourceUrls(item.value(), urls);
        }
        else if (node.is_array())
        {
            for (const auto& item : node)
                collectSourceUrls(item, urls);
        }
    }

    bool validMorningSnapshot(const MorningStockSnapshot& snapshot)
    {
        return !snapshot.symbol.empty() && std::isfinite(snapshot.price) &&
            snapshot.price > 0.0 && std::isfinite(snapshot.previousClose) &&
            snapshot.previousClose > 0.0 && std::isfinite(snapshot.dayHigh) &&
            std::isfinite(snapshot.dayLow) &&
            snapshot.dayHigh >= snapshot.dayLow;
    }

    void setIndicativeMorningLevels(
        const MorningStockSnapshot& snapshot,
        MorningScanResult& result)
    {
        const double dayRange = std::max(
            snapshot.dayHigh - snapshot.dayLow, snapshot.price * 0.01);
        const double riskDistance = std::max(
            snapshot.price * 0.0075, dayRange * 0.5);

        result.entryReference = snapshot.price;
        if (result.signal == "BUY")
        {
            result.indicativeStop = snapshot.price - riskDistance;
            result.indicativeTarget = snapshot.price + riskDistance * 1.5;
        }
        else if (result.signal == "SELL_OR_AVOID")
        {
            result.indicativeStop = snapshot.price + riskDistance;
            result.indicativeTarget = snapshot.price - riskDistance * 1.5;
        }
    }

    std::wstring reviewDialogText(
        const AITradeReviewRequest& request,
        const AITradeReviewResult& review)
    {
        const double risk = std::abs(request.entryPrice - request.stopLoss);
        const double reward = std::abs(request.targetPrice - request.entryPrice);
        const double rewardRisk = risk > 0.0 ? reward / risk : 0.0;

        std::ostringstream stream;
        stream << std::fixed << std::setprecision(2)
            << "SIMULATION ONLY - no broker order will be placed.\n\n"
            << sideName(request.signal) << " " << request.symbol << "\n"
            << "Quantity: " << request.quantity << "\n"
            << "Simulated equity: " << request.simulatedEquity << "\n"
            << "Entry: " << request.entryPrice << "\n"
            << "Stop loss: " << request.stopLoss << "\n"
            << "Target: " << request.targetPrice << "\n"
            << "Reward/risk: " << rewardRisk << "\n"
            << "Signal probability: " << request.probability << "\n\n"
            << "AI review: " << review.decision << "\n"
            << "AI confidence: " << review.confidence << "\n"
            << "Risk: " << review.riskLevel << "\n";

        if (!review.summary.empty())
            stream << review.summary;
        else if (!review.error.empty())
            stream << "AI review unavailable: " << review.error;

        if (!review.risks.empty())
        {
            stream << "\n\nRisks:";
            for (const auto& riskText : review.risks)
                stream << "\n- " << riskText;
        }

        stream << "\n\nThe voice notification is AI-generated.";
        if (review.apiSucceeded && review.decision == "APPROVE_SIMULATION")
            stream << "\n\nOpen this simulated position?";
        else
            stream << "\n\nThe simulated entry was blocked.";

        return widen(stream.str());
    }
}

bool OpenAITradeAdvisor::isConfigured()
{
    return !environmentValue("OPENAI_API_KEY").empty();
}

bool OpenAITradeAdvisor::validateProtectiveLevels(
    Signal signal,
    double entryPrice,
    double stopLoss,
    double targetPrice,
    double minimumRewardRisk)
{
    if (!std::isfinite(entryPrice) || !std::isfinite(stopLoss) ||
        !std::isfinite(targetPrice) || entryPrice <= 0.0)
        return false;

    const bool correctlySided = signal == Signal::BUY
        ? (stopLoss < entryPrice && targetPrice > entryPrice)
        : signal == Signal::SELL
        ? (stopLoss > entryPrice && targetPrice < entryPrice)
        : false;
    if (!correctlySided) return false;

    const double risk = std::abs(entryPrice - stopLoss);
    const double reward = std::abs(targetPrice - entryPrice);
    return risk > 0.0 && reward / risk >= minimumRewardRisk;
}

AITradeReviewResult OpenAITradeAdvisor::analyze(
    const AITradeReviewRequest& request)
{
    AITradeReviewResult result;

    if (request.quantity < 1 || request.simulatedEquity <= 0.0)
    {
        result.error = "Capital-aware position sizing rejected the trade";
        return result;
    }

    if (!validateProtectiveLevels(
        request.signal, request.entryPrice, request.stopLoss,
        request.targetPrice))
    {
        result.error = "Protective stop/target validation failed";
        return result;
    }

    const std::string apiKey = environmentValue("OPENAI_API_KEY");
    if (apiKey.empty())
    {
        result.error = "OPENAI_API_KEY is not set";
        return result;
    }

    std::string model = environmentValue("OPENAI_TRADE_MODEL");
    if (model.empty()) model = "gpt-5.6";

    const double sellPressure = request.market.sellPressure > 0.0
        ? request.market.sellPressure : 1.0;
    const json snapshot = {
        {"simulation_only", true},
        {"symbol", request.symbol},
        {"side", sideName(request.signal)},
        {"quantity", request.quantity},
        {"simulated_equity", request.simulatedEquity},
        {"strategy_probability", request.probability},
        {"entry", request.entryPrice},
        {"stop_loss", request.stopLoss},
        {"target", request.targetPrice},
        {"estimated_round_trip_charges", request.estimatedCharges},
        {"indicators", {
            {"rsi", request.market.rsi},
            {"vwap", request.market.vwap},
            {"support", request.market.support},
            {"resistance", request.market.resistance},
            {"atr", request.market.atr},
            {"ema50", request.market.ema50},
            {"adx", request.market.adx},
            {"volume_spike", request.market.volumeSpike}
        }},
        {"order_book", {
            {"buy_pressure", request.market.buyPressure},
            {"sell_pressure", request.market.sellPressure},
            {"buy_sell_imbalance", request.market.buyPressure / sellPressure}
        }},
        {"recent_closes_oldest_to_newest", request.recentCloses}
    };

    const json schema = {
        {"type", "object"},
        {"properties", {
            {"decision", {
                {"type", "string"},
                {"enum", {"APPROVE_SIMULATION", "REJECT", "WAIT"}}
            }},
            {"risk_level", {
                {"type", "string"},
                {"enum", {"LOW", "MEDIUM", "HIGH"}}
            }},
            {"confidence", {
                {"type", "number"}, {"minimum", 0.0}, {"maximum", 1.0}
            }},
            {"summary", { {"type", "string"} }},
            {"risks", {
                {"type", "array"},
                {"items", { {"type", "string"} }},
                {"maxItems", 5}
            }},
            {"audio_message", { {"type", "string"} }}
        }},
        {"required", {
            "decision", "risk_level", "confidence", "summary", "risks",
            "audio_message"
        }},
        {"additionalProperties", false}
    };

    const std::string instructions =
        "You are a conservative technical trade-reviewer for a paper-trading "
        "simulation. Analyze only the supplied snapshot. Do not claim access to "
        "news, fundamentals, charts, or market data that were not supplied. "
        "The deterministic application owns the entry, stop loss, target, and "
        "order controls; never change them and never imply that a live order was "
        "placed. Prefer WAIT or REJECT when indicators conflict, liquidity is "
        "weak, charges undermine the setup, or risk is high. APPROVE_SIMULATION "
        "only for a coherent setup with confidence at least 0.70 and no HIGH "
        "risk classification. Keep the summary and audio message concise.";

    const json body = {
        {"model", model},
        {"reasoning", { {"mode", "pro"} }},
        {"store", false},
        {"max_output_tokens", 3000},
        {"instructions", instructions},
        {"input", "Review this strong-signal snapshot:\n" + snapshot.dump()},
        {"text", {
            {"format", {
                {"type", "json_schema"},
                {"name", "trade_review"},
                {"strict", true},
                {"schema", schema}
            }}
        }}
    };

    const HttpResult response = postOpenAI(
        L"/v1/responses", apiKey, body.dump());
    if (response.statusCode < 200 || response.statusCode >= 300)
    {
        result.error = safeApiError(response);
        return result;
    }

    try
    {
        const json apiResponse = json::parse(response.body);
        const std::string output = responseOutputText(apiResponse);
        if (output.empty())
        {
            result.error = "OpenAI returned no structured trade review";
            return result;
        }

        const json review = json::parse(output);
        result.decision = review.at("decision").get<std::string>();
        result.riskLevel = review.at("risk_level").get<std::string>();
        result.confidence = review.at("confidence").get<double>();
        result.summary = review.at("summary").get<std::string>();
        result.risks = review.at("risks").get<std::vector<std::string>>();
        result.audioMessage = review.at("audio_message").get<std::string>();

        const bool validDecision = result.decision == "APPROVE_SIMULATION" ||
            result.decision == "REJECT" || result.decision == "WAIT";
        const bool validRisk = result.riskLevel == "LOW" ||
            result.riskLevel == "MEDIUM" || result.riskLevel == "HIGH";
        if (!validDecision || !validRisk || !std::isfinite(result.confidence) ||
            result.confidence < 0.0 || result.confidence > 1.0 ||
            result.summary.empty())
        {
            result.error = "OpenAI review failed local schema validation";
            return result;
        }

        // A model response cannot bypass the deterministic conservative gate.
        if (result.decision == "APPROVE_SIMULATION" &&
            (result.confidence < 0.70 || result.riskLevel == "HIGH"))
        {
            result.decision = "WAIT";
            result.summary = "Local risk gate changed the AI approval to WAIT. " +
                result.summary;
        }

        result.apiSucceeded = true;
        return result;
    }
    catch (const std::exception& error)
    {
        result.error = std::string("Invalid structured review: ") + error.what();
        return result;
    }
}

MorningScanResult OpenAITradeAdvisor::analyzeMorningScan(
    const std::vector<MorningStockSnapshot>& snapshots)
{
    MorningScanResult result;

    json quoteData = json::array();
    std::vector<MorningStockSnapshot> validSnapshots;
    for (const auto& snapshot : snapshots)
    {
        if (!validMorningSnapshot(snapshot)) continue;
        validSnapshots.push_back(snapshot);

        const double sellPressure = snapshot.sellPressure > 0.0
            ? snapshot.sellPressure : 1.0;
        quoteData.push_back({
            {"symbol", snapshot.symbol},
            {"last_price", snapshot.price},
            {"open", snapshot.open},
            {"previous_close", snapshot.previousClose},
            {"day_high", snapshot.dayHigh},
            {"day_low", snapshot.dayLow},
            {"vwap", snapshot.vwap},
            {"volume", snapshot.volume},
            {"change_percent", snapshot.changePercent},
            {"buy_sell_imbalance", snapshot.buyPressure / sellPressure},
            {"affordable_units_for_4000_simulation", snapshot.affordableUnits}
        });
    }

    if (validSnapshots.empty())
    {
        result.error = "No valid morning quotes were available";
        return result;
    }

    const std::string apiKey = environmentValue("OPENAI_API_KEY");
    if (apiKey.empty())
    {
        result.error = "OPENAI_API_KEY is not set";
        return result;
    }

    std::string model = environmentValue("OPENAI_MORNING_MODEL");
    if (model.empty()) model = "gpt-5.6-terra";

    const json schema = {
        {"type", "object"},
        {"properties", {
            {"symbol", { {"type", "string"} }},
            {"signal", {
                {"type", "string"},
                {"enum", {"BUY", "SELL_OR_AVOID", "NO_TRADE"}}
            }},
            {"outlook", {
                {"type", "string"},
                {"enum", {"RISE", "FALL", "MIXED"}}
            }},
            {"research_quality", {
                {"type", "string"},
                {"enum", {"CURRENT_SOURCES", "QUOTE_ONLY", "INSUFFICIENT"}}
            }},
            {"confidence", {
                {"type", "number"}, {"minimum", 0.0}, {"maximum", 1.0}
            }},
            {"summary", { {"type", "string"} }},
            {"reasons", {
                {"type", "array"},
                {"items", { {"type", "string"} }},
                {"maxItems", 5}
            }},
            {"risks", {
                {"type", "array"},
                {"items", { {"type", "string"} }},
                {"maxItems", 5}
            }},
            {"audio_message", { {"type", "string"} }}
        }},
        {"required", {
            "symbol", "signal", "outlook", "research_quality",
            "confidence", "summary", "reasons", "risks", "audio_message"
        }},
        {"additionalProperties", false}
    };

    std::time_t now = std::time(nullptr);
    tm localTime{};
    localtime_s(&localTime, &now);
    std::ostringstream date;
    date << std::put_time(&localTime, "%Y-%m-%d %H:%M IST");

    const std::string instructions =
        "You are a conservative morning research assistant for an Indian cash-"
        "market paper-trading simulator. Use the supplied Groww quotes as the "
        "only numeric market data. Search for current, company-specific evidence "
        "only when useful. Never guarantee that a stock will rise or fall, never "
        "invent prices or news, and never say an order was placed. Select at most "
        "one symbol. BUY requires coherent quote evidence, affordable_units above "
        "zero, current-source support when news is material, and confidence of at "
        "least 0.70. SELL_OR_AVOID means bearish or avoid buying; it does not "
        "authorize a live short sale. Use NO_TRADE whenever evidence conflicts, "
        "is stale, or is insufficient. Keep the result concise.";

    const json body = {
        {"model", model},
        {"reasoning", { {"effort", "high"} }},
        {"store", false},
        {"max_output_tokens", 3000},
        {"instructions", instructions},
        {"tools", { {
            {"type", "web_search"},
            {"filters", {
                {"allowed_domains", {
                    "www.nseindia.com", "www.bseindia.com",
                    "www.sebi.gov.in", "www.reuters.com"
                }}
            }},
            {"user_location", {
                {"type", "approximate"},
                {"country", "IN"},
                {"city", "Mumbai"},
                {"region", "Maharashtra"}
            }}
        } }},
        {"tool_choice", "auto"},
        {"include", {"web_search_call.action.sources"}},
        {"input", "As of " + date.str() +
            ", research this bounded morning watchlist and return one "
            "simulation signal or NO_TRADE:\n" + quoteData.dump()},
        {"text", {
            {"format", {
                {"type", "json_schema"},
                {"name", "morning_stock_scan"},
                {"strict", true},
                {"schema", schema}
            }}
        }}
    };

    const HttpResult response = postOpenAI(
        L"/v1/responses", apiKey, body.dump());
    if (response.statusCode < 200 || response.statusCode >= 300)
    {
        result.error = safeApiError(response);
        return result;
    }

    try
    {
        const json apiResponse = json::parse(response.body);
        const std::string output = responseOutputText(apiResponse);
        if (output.empty())
        {
            result.error = "OpenAI returned no morning scan result";
            return result;
        }

        const json review = json::parse(output);
        result.symbol = review.at("symbol").get<std::string>();
        result.signal = review.at("signal").get<std::string>();
        result.outlook = review.at("outlook").get<std::string>();
        result.researchQuality =
            review.at("research_quality").get<std::string>();
        result.confidence = review.at("confidence").get<double>();
        result.summary = review.at("summary").get<std::string>();
        result.reasons = review.at("reasons").get<std::vector<std::string>>();
        result.risks = review.at("risks").get<std::vector<std::string>>();
        result.audioMessage = review.at("audio_message").get<std::string>();
        collectSourceUrls(apiResponse, result.sourceUrls);

        const bool validSignal = result.signal == "BUY" ||
            result.signal == "SELL_OR_AVOID" || result.signal == "NO_TRADE";
        const bool validOutlook = result.outlook == "RISE" ||
            result.outlook == "FALL" || result.outlook == "MIXED";
        const bool validQuality = result.researchQuality == "CURRENT_SOURCES" ||
            result.researchQuality == "QUOTE_ONLY" ||
            result.researchQuality == "INSUFFICIENT";
        if (!validSignal || !validOutlook || !validQuality ||
            !std::isfinite(result.confidence) || result.confidence < 0.0 ||
            result.confidence > 1.0 || result.summary.empty())
        {
            result.error = "Morning scan failed local schema validation";
            return result;
        }

        const MorningStockSnapshot* selected = nullptr;
        for (const auto& snapshot : validSnapshots)
        {
            if (snapshot.symbol == result.symbol)
            {
                selected = &snapshot;
                break;
            }
        }

        if (result.signal != "NO_TRADE" && !selected)
        {
            result.error = "Morning scan selected a symbol outside the watchlist";
            return result;
        }

        if (result.sourceUrls.empty() &&
            result.researchQuality == "CURRENT_SOURCES")
            result.researchQuality = "QUOTE_ONLY";

        if (result.signal != "NO_TRADE" &&
            (result.confidence < 0.70 ||
                (result.signal == "BUY" && selected->affordableUnits < 1)))
        {
            result.signal = "NO_TRADE";
            result.outlook = "MIXED";
            result.summary =
                "Local confidence/capital gate changed the result to NO_TRADE. " +
                result.summary;
        }

        if (selected)
            setIndicativeMorningLevels(*selected, result);

        result.apiSucceeded = true;
        return result;
    }
    catch (const std::exception& error)
    {
        result.error = std::string("Invalid morning scan response: ") + error.what();
        return result;
    }
}

void OpenAITradeAdvisor::notifyMorningScan(const MorningScanResult& result)
{
    std::string spoken = result.audioMessage;
    if (spoken.empty())
    {
        spoken = "Morning paper trading scan. " + result.signal;
        if (!result.symbol.empty()) spoken += " for " + result.symbol;
        spoken += ". " + (result.summary.empty() ? result.error : result.summary);
    }
    if (!speakText(spoken)) MessageBeep(MB_ICONINFORMATION);

    std::ostringstream stream;
    stream << std::fixed << std::setprecision(2)
        << "MORNING RESEARCH - SIMULATION ONLY\n"
        << "No broker order will be placed.\n\n";

    if (!result.apiSucceeded)
    {
        stream << "Signal: NO_TRADE\nResearch unavailable: " << result.error;
    }
    else
    {
        stream << "Signal: " << result.signal << "\n"
            << "Symbol: " << (result.symbol.empty() ? "None" : result.symbol) << "\n"
            << "Outlook: " << result.outlook << "\n"
            << "Confidence: " << result.confidence << "\n"
            << "Research quality: " << result.researchQuality << "\n";
        if (result.signal != "NO_TRADE")
        {
            stream << "Reference price: " << result.entryReference << "\n"
                << "Indicative stop: " << result.indicativeStop << "\n"
                << "Indicative target: " << result.indicativeTarget << "\n";
        }
        stream << "\n" << result.summary;

        if (!result.reasons.empty())
        {
            stream << "\n\nEvidence:";
            for (const auto& reason : result.reasons)
                stream << "\n- " << reason;
        }
        if (!result.risks.empty())
        {
            stream << "\n\nRisks:";
            for (const auto& risk : result.risks)
                stream << "\n- " << risk;
        }
        if (!result.sourceUrls.empty())
        {
            stream << "\n\nSources:";
            for (const auto& url : result.sourceUrls)
                stream << "\n" << url;
        }
    }

    stream << "\n\nThe voice notification is AI-generated. "
        "This is a research signal, not a guaranteed outcome.";
    const std::wstring message = widen(stream.str());
    MessageBoxW(nullptr, message.c_str(), L"TradeApp morning simulation scan",
        MB_OK | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
}

bool OpenAITradeAdvisor::requestSimulationApproval(
    const AITradeReviewRequest& request,
    const AITradeReviewResult& review)
{
    if (!speakReview(request, review))
        MessageBeep(MB_ICONEXCLAMATION);

    const std::wstring message = reviewDialogText(request, review);
    const bool canApprove = review.apiSucceeded &&
        review.decision == "APPROVE_SIMULATION";

    if (!canApprove)
    {
        MessageBoxW(
            nullptr,
            message.c_str(),
            L"TradeApp simulation review",
            MB_OK | MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);
        return false;
    }

    const int choice = MessageBoxW(
        nullptr,
        message.c_str(),
        L"Approve simulated trade?",
        MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2 |
        MB_TOPMOST | MB_SETFOREGROUND);
    return choice == IDYES;
}

bool OpenAITradeAdvisor::runSelfTest(std::string& message)
{
    const bool longValid = validateProtectiveLevels(
        Signal::BUY, 100.0, 98.0, 103.0, 1.25);
    const bool shortValid = validateProtectiveLevels(
        Signal::SELL, 100.0, 102.0, 97.0, 1.25);
    const bool wrongLongBlocked = !validateProtectiveLevels(
        Signal::BUY, 100.0, 101.0, 103.0, 1.25);
    const bool poorRewardBlocked = !validateProtectiveLevels(
        Signal::SELL, 100.0, 102.0, 99.0, 1.25);

    const bool passed = longValid && shortValid &&
        wrongLongBlocked && poorRewardBlocked;
    message = passed
        ? "Protective-level and reward/risk gates passed; no network request was made."
        : "Protective-level self-test failed.";
    return passed;
}

bool OpenAITradeAdvisor::runMorningScanSelfTest(std::string& message)
{
    MorningStockSnapshot valid;
    valid.symbol = "TEST";
    valid.price = 100.0;
    valid.previousClose = 99.0;
    valid.dayHigh = 102.0;
    valid.dayLow = 98.0;

    MorningStockSnapshot invalid = valid;
    invalid.price = 0.0;

    MorningScanResult buy;
    buy.signal = "BUY";
    setIndicativeMorningLevels(valid, buy);
    MorningScanResult sell;
    sell.signal = "SELL_OR_AVOID";
    setIndicativeMorningLevels(valid, sell);

    const bool passed = validMorningSnapshot(valid) &&
        !validMorningSnapshot(invalid) &&
        validateProtectiveLevels(Signal::BUY, buy.entryReference,
            buy.indicativeStop, buy.indicativeTarget, 1.49) &&
        validateProtectiveLevels(Signal::SELL, sell.entryReference,
            sell.indicativeStop, sell.indicativeTarget, 1.49);
    message = passed
        ? "Morning quote and indicative stop/target checks passed; no network request was made."
        : "Morning scan self-test failed.";
    return passed;
}
