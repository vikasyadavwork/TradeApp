# TradeApp

TradeApp was built as a learning project to practice advanced C++ concepts through a stock-market analysis and paper-trading application. It uses C++20, object-oriented design, STL containers, API integration, and modular strategy components.

## What it does

- Reads market quotes and historical candles through a Groww API wrapper.
- Builds candles and calculates indicators for strategy evaluation.
- Includes breakout, RSI, support/resistance, and liquidity-sweep strategy components.
- Tracks simulated positions, risk limits, estimated charges, and trade logs.
- Includes historical replay helpers and a console price chart.
- Supports AI-assisted signal review and a morning watchlist scan.

The current build is locked to paper trading: order requests are blocked inside `GrowAPI`.

## C++ concepts practiced

- Classes, encapsulation, inheritance, and virtual strategy interfaces.
- STL containers such as `std::vector` and `std::deque` for market data and price history.
- Separate headers and source files for networking, parsing, indicators, strategies, and execution.
- JSON parsing with the bundled nlohmann/json header.
- Exception handling, file logging, and Windows HTTP integration.
- Time-based processing with `std::chrono` and `std::this_thread::sleep_for`.

## Build and check

Use Windows with Visual Studio 2022, the Desktop development with C++ workload, and a Windows SDK. The x64 project currently selects the MSVC v143 toolset version `14.38.33130`; install that version or retarget the project to your installed v143 toolset.

Open `TradeApp.sln`, select **Debug | x64**, and build. From a Visual Studio Developer PowerShell at the repository root:

```powershell
msbuild .\TradeApp.sln /t:Build /p:Configuration=Debug /p:Platform=x64
.\x64\Debug\TradeApp.exe --verify-simulation-lock
.\x64\Debug\TradeApp.exe --verify-ai-integration
```

The verification commands run offline. To run the quote-driven simulation, configure `GROWW_ACCESS_TOKEN` and, for AI features, `OPENAI_API_KEY` in your environment. Keep credentials out of source files.

```powershell
.\x64\Debug\TradeApp.exe --duration-seconds 300
```

See [simulation setup](TradeApp/SIMULATION_SETUP.md) for the available settings and the signal-review flow.

## Project layout

| Area | Main files |
| --- | --- |
| Application entry point | `TradeApp/TradeApp.cpp` |
| API and HTTP requests | `GrowAPI`, `HttpClient` |
| Market data and indicators | `MarketDataParser`, `CandleBuilder`, `IndicatorEngine` |
| Strategy evaluation | `StrategyEngine` and individual strategy classes |
| Simulation and positions | `TradingEngine`, `MultiSymbolTradingEngine`, `PositionManager` |
| AI review | `OpenAITradeAdvisor` |
| Replay and output | `Backtester`, `BacktestFeed`, `TradeLogger`, `ConsolePriceChart` |
