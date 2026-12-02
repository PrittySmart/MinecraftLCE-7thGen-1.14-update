#pragma once

#include <array>
#include <map>
#include <string>

namespace Play {
struct Quote {
    const char *input;
    const char *output;
    int required;
    int supplied;
    int owned;
    int stock;
};

class Trader {
public:
    enum Result { Ready, Traded, SoldOut, NeedItems };
    Trader();

    Quote quote(int slot) const;
    Result trade(int slot);
    int experience() const { return xp; }
    int rank() const;
    int rankPercent() const;

private:
    int xp = 0;
    std::map<std::string, int> inventory;
    std::array<std::array<int, 2>, 5> used = {};
};
}
