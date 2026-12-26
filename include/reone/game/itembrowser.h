#pragma once
#include <algorithm>
#include <string>

namespace reone::game {
// Localized UTF-8 comparison, independent of the OS locale. Treat yo as e.
inline std::string tradeName(std::string text) {
    for (size_t i=0;i<text.size();++i) {
        auto c = static_cast<unsigned char>(text[i]);
        if (c>='A' && c<='Z') text[i] += 'a'-'A';
        if ((c!=0xd0 && c!=0xd1) || i+1==text.size()) continue;
        auto n = static_cast<unsigned char>(text[i+1]);
        if ((c==0xd0 && n==0x81) || (c==0xd1 && n==0x91)) {
            text[i]=char(0xd0); text[i+1]=char(0xb5);
        } else if (c==0xd0 && n>=0x90 && n<=0xaf) {
            text[i]=char(n<0xa0 ? 0xd0 : 0xd1);
            text[i+1]=char(n<0xa0 ? n+32 : n-32);
        }
        ++i;
    }
    return text;
}


struct ItemBrowser {
    std::string query;
    size_t matches {};
    int order {}, category {}, pressed {-1};
    bool stacks {}, typing {};
    template<class List, class Name, class Count, class Price>
    void apply(List &items, Name name, Count count, Price price) {
        auto needle = tradeName(query);
        items.erase(std::remove_if(items.begin(),items.end(),[&](const auto &row) {
            return (stacks && count(row)<2) ||
                (!needle.empty() && tradeName(name(row)).find(needle)==std::string::npos);
        }),items.end());
        matches=items.size();
        if (order) std::stable_sort(items.begin(),items.end(),[&](const auto &a,const auto &b) {
            if (order==2 && count(a)!=count(b)) return count(a)>count(b);
            if (order>=3 && price(a)!=price(b)) return order==3 ? price(a)<price(b) : price(a)>price(b);
            return tradeName(name(a))<tradeName(name(b));
        });
    }
    static constexpr int edges[5]={-295,-70,67,211,295};
};
} // namespace reone::game
