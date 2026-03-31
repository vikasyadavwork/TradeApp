# TradeApp AI simulation setup

This build is intentionally locked to paper trading. `GrowAPI` ignores attempts
to enable live trading, and `MultiSymbolTradingEngine` always invokes the engine
in simulation mode.

## Required session variables

Open PowerShell in this folder and set the credentials for the current process.
Do not paste either key into source code or commit it.

```powershell
$env:GROWW_ACCESS_TOKEN = (Get-Content -Raw -LiteralPath "C:\Users\ITS00\source\repos\TradeApp\groww_token.txt").Trim()
$env:OPENAI_API_KEY = "your-separately-billed-OpenAI-API-key"
```

Optional settings:

```powershell
$env:OPENAI_TRADE_MODEL = "gpt-5.6"
$env:OPENAI_MORNING_MODEL = "gpt-5.6-terra"
$env:OPENAI_TTS_VOICE = "cedar"
$env:OPENAI_TTS_ENABLED = "1"
```

ChatGPT Pro and OpenAI API billing are separate. The engine uses high-cost,
high-latency pro reasoning only after the local strategy emits a strong signal.
It also calls the speech API for an AI-generated voice alert.

## Build and verify

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" "TradeApp.vcxproj" /t:Build /p:Configuration=Debug /p:Platform=x64
.\x64\Debug\TradeApp.exe --verify-simulation-lock
.\x64\Debug\TradeApp.exe --verify-ai-integration
```

Both verification commands are offline. The first proves that normal and
accidental-live order requests are blocked. The second validates long/short
stop-loss, target, and minimum reward/risk geometry.

## Run

```powershell
.\x64\Debug\TradeApp.exe --duration-seconds 300
```

The quote feed is read from Groww. After warm-up, each strong BUY or SELL signal
must pass all of these gates:

1. Existing trend, ADX, momentum, order-book, VWAP, RSI, cooldown, trade-count,
   loss-limit, and estimated-charge filters.
2. Capital-aware sizing against ₹4,000 simulated equity: at most 90% capital,
   at most 1% initial stop risk, at most 10 units, and at most 3 closed trades
   per day.
3. Initial stop loss at 2 ATR and target at 3 ATR (1.5 initial reward/risk).
4. A structured OpenAI Responses API review.
5. A local confidence/risk validation that the model cannot override.
6. An audio alert and an explicit Yes/No paper-trade prompt (default is No).

Missing credentials, network/API errors, invalid model output, AI rejection, or
user rejection all fail closed. A run may correctly produce zero trades when no
setup survives the gates; the program never forces a trade to meet a quota.

## Morning no-trade research fallback

At 09:45 IST, if no simulated position has started, the process performs one
bounded morning scan. It fetches one current NSE quote for each of these liquid
large-cap symbols:

`RELIANCE`, `HDFCBANK`, `ICICIBANK`, `INFY`, `TCS`, `SBIN`, `BHARTIARTL`, `LT`.

It then makes one OpenAI Responses API call with web search restricted to NSE,
BSE, SEBI, and Reuters sources. The output is `BUY`, `SELL_OR_AVOID`, or
`NO_TRADE`, with confidence, evidence, risks, source URLs, and indicative
1:1.5 stop/target levels. `SELL_OR_AVOID` is a bearish/avoid-buying research
signal and does not authorize a short sale. Confidence below 0.70, an invalid
symbol, missing evidence, or an unaffordable BUY is changed locally to
`NO_TRADE`. No position is opened by the morning scan.

The default cutoff can be changed for the current PowerShell session:

```powershell
$env:MORNING_SCAN_HOUR = "9"
$env:MORNING_SCAN_MINUTE = "45"
```

The scheduled fallback only runs from the cutoff until 11:30 IST and only once
per process. Run it immediately for a manual API test with:

```powershell
.\x64\Debug\TradeApp.exe --morning-scan-now
```

The scan uses an AI-generated audio notification and a visible research dialog.
It does not guarantee that a stock will rise or fall and never places an order.
