#pragma once
#include <vector>
#include "Candle.h"

class VolumeSpikeDetector
{
public:
    static bool isSpike(const std::vector<Candle>& candles);
};