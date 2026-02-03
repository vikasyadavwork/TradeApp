#include "VolumeSpikeDetector.h"

bool VolumeSpikeDetector::isSpike(const std::vector<Candle>& candles)
{
    if (candles.size() < 20)
        return false;

    double avgVolume = 0;

    for (size_t i = candles.size() - 20; i + 1 < candles.size(); ++i)
        avgVolume += candles[i].volume;

    avgVolume /= 19;

    double currentVolume = candles.back().volume;

    return currentVolume > avgVolume * 2;
}
