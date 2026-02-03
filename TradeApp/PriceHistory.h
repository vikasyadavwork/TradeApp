#pragma once
#include <vector>

class PriceHistory
{
private:
    std::vector<double> prices;
    int maxSize;

public:
    PriceHistory(int size = 50);

    void addPrice(double price);

    const std::vector<double>& getPrices() const;

    bool isReady(int required) const;
};