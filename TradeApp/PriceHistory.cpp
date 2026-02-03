#include "PriceHistory.h"

PriceHistory::PriceHistory(int size)
{
    maxSize = size;
}

void PriceHistory::addPrice(double price)
{
    prices.push_back(price);

    if (prices.size() > maxSize)
        prices.erase(prices.begin());
}

const std::vector<double>& PriceHistory::getPrices() const
{
    return prices;
}

bool PriceHistory::isReady(int required) const
{
    return prices.size() >= required;
}