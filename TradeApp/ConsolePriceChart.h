#pragma once

#include <vector>
#include <iostream>
#include <algorithm>
#include <iomanip>

class ConsolePriceChart
{
public:

    static void draw(const std::vector<double>& prices,
        int width = 120,
        int height = 20)
    {
        if (prices.empty())
            return;

        double minPrice = *std::min_element(prices.begin(), prices.end());
        double maxPrice = *std::max_element(prices.begin(), prices.end());

        double range = maxPrice - minPrice;
        if (range == 0)
            range = 1;

        // compress prices to chart width
        std::vector<double> compressed(width);

        double step = (double)prices.size() / width;

        for (int i = 0; i < width; i++)
        {
            int idx = std::min((int)(i * step), (int)prices.size() - 1);
            compressed[i] = prices[idx];
        }

        std::vector<int> scaled(width);

        for (int i = 0; i < width; i++)
        {
            double n = (compressed[i] - minPrice) / range;
            scaled[i] = (int)(n * (height - 1));
        }

        std::cout << "\n\n";
        std::cout << "================ PRICE CHART ================\n\n";

        for (int row = height - 1; row >= 0; row--)
        {
            double priceLevel =
                minPrice + (range * row / (height - 1));

            std::cout << std::setw(7)
                << std::fixed
                << std::setprecision(2)
                << priceLevel << " | ";

            for (int col = 0; col < width; col++)
            {
                if (col == 0)
                {
                    if (scaled[col] == row)
                        std::cout << "*";
                    else
                        std::cout << " ";
                }
                else
                {
                    int prev = scaled[col - 1];
                    int curr = scaled[col];

                    int top = std::max(prev, curr);
                    int bottom = std::min(prev, curr);

                    if (row >= bottom && row <= top)
                        std::cout << "*";
                    else
                        std::cout << " ";
                }
            }

            std::cout << "\n";
        }

        std::cout << "        +";

        for (int i = 0; i < width + 2; i++)
            std::cout << "-";

        std::cout << "\n";

        std::cout << "          ";

        for (int i = 0; i < width; i += 20)
            std::cout << "|";

        std::cout << "\n\n";
        std::cout << "Min Price: " << minPrice
            << "   Max Price: " << maxPrice << "\n";

        std::cout << "=============================================\n";
    }
};