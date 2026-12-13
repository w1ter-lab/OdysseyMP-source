#pragma once
#include <filesystem>
#include <fstream>
#include <set>
#include <deque>
#include <string>
#include <string_view>
#include "reone/system/logutil.h"

namespace reone::game::badges {

struct Entry { const char *id, *title, *ru, *goal, *goalRu; bool secret = false; bool event = false; };
inline constexpr Entry catalogue[] = {
    {"cards", "A winning hand", u8"\u041a\u043e\u0437\u044b\u0440\u044c \u0432 \u0440\u0443\u043a\u0430\u0432\u0435", "Win a wager in Pazaak.", u8"\u0412\u044b\u0438\u0433\u0440\u0430\u0442\u044c \u043f\u0430\u0440\u0442\u0438\u044e \u0432 \u043f\u0430\u0437\u0430\u043a \u043d\u0430 \u0434\u0435\u043d\u044c\u0433\u0438."},
    {"stakes", "Double or nothing", u8"\u0412\u0430-\u0431\u0430\u043d\u043a", "Win at least 100 credits in one Pazaak match.", u8"\u0412\u044b\u0438\u0433\u0440\u0430\u0442\u044c \u043e\u0442 100 \u043a\u0440\u0435\u0434\u0438\u0442\u043e\u0432 \u0437\u0430 \u043f\u0430\u0440\u0442\u0438\u044e \u0432 \u043f\u0430\u0437\u0430\u043a."},
    {"salvage", "Spare parts", u8"\u0412\u0441\u0451 \u0432 \u0434\u0435\u043b\u043e", "Break down an item for materials.", u8"\u0420\u0430\u0437\u043e\u0431\u0440\u0430\u0442\u044c \u043f\u0440\u0435\u0434\u043c\u0435\u0442 \u043d\u0430 \u043c\u0430\u0442\u0435\u0440\u0438\u0430\u043b\u044b."},
    {"build", "Made by hand", u8"\u0421\u0432\u043e\u0438\u043c\u0438 \u0440\u0443\u043a\u0430\u043c\u0438", "Craft an item from components.", u8"\u0421\u043e\u0437\u0434\u0430\u0442\u044c \u043f\u0440\u0435\u0434\u043c\u0435\u0442 \u0438\u0437 \u043a\u043e\u043c\u043f\u043e\u043d\u0435\u043d\u0442\u043e\u0432."},
    {"chem", "Field chemist", u8"\u041f\u043e\u043b\u0435\u0432\u043e\u0439 \u0445\u0438\u043c\u0438\u043a", "Craft an item using chemicals.", u8"\u0421\u043e\u0437\u0434\u0430\u0442\u044c \u043f\u0440\u0435\u0434\u043c\u0435\u0442 \u0438\u0437 \u0445\u0438\u043c\u0438\u043a\u0430\u0442\u043e\u0432."},
    {"master", "Masterwork", u8"\u0422\u043e\u043d\u043a\u0430\u044f \u0440\u0430\u0431\u043e\u0442\u0430", "Craft a recipe requiring skill rank 15 or more.", u8"\u0421\u043e\u0437\u0434\u0430\u0442\u044c \u043f\u0440\u0435\u0434\u043c\u0435\u0442 \u0441 \u0442\u0440\u0435\u0431\u043e\u0432\u0430\u043d\u0438\u0435\u043c \u043d\u0430\u0432\u044b\u043a\u0430 \u043e\u0442 15."},
    {"locksmith", "Safecracker", u8"\u041c\u0435\u0434\u0432\u0435\u0436\u0430\u0442\u043d\u0438\u043a", "Pick a door lock of difficulty 25 or higher.", u8"\u0412\u0441\u043a\u0440\u044b\u0442\u044c \u0434\u0432\u0435\u0440\u044c \u0441\u043e \u0441\u043b\u043e\u0436\u043d\u043e\u0441\u0442\u044c\u044e \u0437\u0430\u043c\u043a\u0430 \u043e\u0442 25."},
    {"recover", "Finders keepers", u8"\u041f\u0440\u0438\u0433\u043e\u0434\u0438\u0442\u0441\u044f", "Recover a trap intact.", u8"\u0421\u043d\u044f\u0442\u044c \u043b\u043e\u0432\u0443\u0448\u043a\u0443 \u0438 \u0437\u0430\u0431\u0440\u0430\u0442\u044c \u0435\u0451 \u0441 \u0441\u043e\u0431\u043e\u0439."},
    {"expert", "Nerves of steel", u8"\u0421\u0442\u0430\u043b\u044c\u043d\u044b\u0435 \u043d\u0435\u0440\u0432\u044b", "Disarm or recover a trap of difficulty 20+.", u8"\u041e\u0431\u0435\u0437\u0432\u0440\u0435\u0434\u0438\u0442\u044c \u0438\u043b\u0438 \u0441\u043d\u044f\u0442\u044c \u043b\u043e\u0432\u0443\u0448\u043a\u0443 \u0441\u043b\u043e\u0436\u043d\u043e\u0441\u0442\u0438 20+."},
    {"artisan", "Full cycle", u8"\u041f\u043e\u043b\u043d\u044b\u0439 \u0446\u0438\u043a\u043b", "Break down gear and craft with both materials.", u8"\u0420\u0430\u0437\u043e\u0431\u0440\u0430\u0442\u044c \u043f\u0440\u0435\u0434\u043c\u0435\u0442 \u0438 \u043e\u0441\u0432\u043e\u0438\u0442\u044c \u043e\u0431\u0430 \u0432\u0438\u0434\u0430 \u043a\u0440\u0430\u0444\u0442\u0430."},
    {"infiltrate", "No loose ends", u8"\u0411\u0435\u0437 \u0448\u0443\u043c\u0430", "Pick a difficult lock (25+) and recover a trap.", u8"\u0412\u0441\u043a\u0440\u044b\u0442\u044c \u0437\u0430\u043c\u043e\u043a \u043e\u0442 25 \u0438 \u0437\u0430\u0431\u0440\u0430\u0442\u044c \u043b\u043e\u0432\u0443\u0448\u043a\u0443."},
    {"versatile", "All in a day's work", u8"\u041d\u0430 \u0432\u0441\u0435 \u0440\u0443\u043a\u0438", "Win a wager, craft an item and pick a lock.", u8"\u0412\u044b\u0438\u0433\u0440\u0430\u0442\u044c \u0441\u0442\u0430\u0432\u043a\u0443, \u0441\u043e\u0437\u0434\u0430\u0442\u044c \u043f\u0440\u0435\u0434\u043c\u0435\u0442 \u0438 \u0432\u0441\u043a\u0440\u044b\u0442\u044c \u0434\u0432\u0435\u0440\u044c."},
    {"crew", "Force Bond", u8"\u0421\u0432\u044f\u0437\u044c \u0421\u0438\u043b\u044b", "Enter a co-op session together.", u8"\u0412\u043e\u0439\u0442\u0438 \u0432 \u043a\u043e\u043e\u043f\u0435\u0440\u0430\u0442\u0438\u0432 \u0432\u043c\u0435\u0441\u0442\u0435."},
    {"journal", "A lead", u8"\u0415\u0441\u0442\u044c \u0437\u0430\u0446\u0435\u043f\u043a\u0430", "Update the quest journal together.", u8"\u041e\u0431\u043d\u043e\u0432\u0438\u0442\u044c \u0436\u0443\u0440\u043d\u0430\u043b \u0437\u0430\u0434\u0430\u043d\u0438\u0439 \u0432 \u043a\u043e\u043e\u043f\u0435."},
    {"security", "No key needed", u8"\u0411\u0435\u0437 \u043a\u043b\u044e\u0447\u0430", "Open a locked door with Security.", u8"\u0412\u0441\u043a\u0440\u044b\u0442\u044c \u0434\u0432\u0435\u0440\u044c \u043d\u0430\u0432\u044b\u043a\u043e\u043c \u0432\u0437\u043b\u043e\u043c\u0430."},
    {"careful", "Steady hands", u8"\u0422\u0432\u0451\u0440\u0434\u0430\u044f \u0440\u0443\u043a\u0430", "Disarm or recover a trap.", u8"\u041e\u0431\u0435\u0437\u0432\u0440\u0435\u0434\u0438\u0442\u044c \u0438\u043b\u0438 \u0441\u043d\u044f\u0442\u044c \u043b\u043e\u0432\u0443\u0448\u043a\u0443."},
    {"harbinger", "Ghost ship", u8"\u041a\u043e\u0440\u0430\u0431\u043b\u044c-\u043f\u0440\u0438\u0437\u0440\u0430\u043a", "Board the Harbinger.", u8"\u041f\u043e\u0434\u043d\u044f\u0442\u044c\u0441\u044f \u043d\u0430 \u0431\u043e\u0440\u0442 \u00ab\u041f\u0440\u0435\u0434\u0432\u0435\u0441\u0442\u043d\u0438\u043a\u0430\u00bb."},
    {"telos", "Next stop: Telos", u8"\u041a\u0443\u0440\u0441 \u043d\u0430 \u0422\u0435\u043b\u043e\u0441", "Reach Citadel Station.", u8"\u0414\u043e\u0431\u0440\u0430\u0442\u044c\u0441\u044f \u0434\u043e \u0441\u0442\u0430\u043d\u0446\u0438\u0438 \u00ab\u0426\u0438\u0442\u0430\u0434\u0435\u043b\u044c\u00bb."},
    {"nar", "Neon nights", u8"\u041d\u0435\u043e\u043d\u043e\u0432\u044b\u0435 \u043d\u043e\u0447\u0438", "Explore Nar Shaddaa.", u8"\u041f\u043e\u0431\u044b\u0432\u0430\u0442\u044c \u043d\u0430 \u041d\u0430\u0440-\u0428\u0430\u0434\u0434\u0430\u0430."},
    {"dantooine", "Old wounds", u8"\u0421\u0442\u0430\u0440\u044b\u0435 \u0440\u0430\u043d\u044b", "Visit Dantooine.", u8"\u041f\u043e\u0431\u044b\u0432\u0430\u0442\u044c \u043d\u0430 \u0414\u0430\u043d\u0442\u0443\u0438\u043d\u0435."},
    {"dxun", "Under the canopy", u8"\u041f\u043e\u0434 \u043f\u043e\u043b\u043e\u0433\u043e\u043c \u043b\u0435\u0441\u0430", "Land on Dxun.", u8"\u0412\u044b\u0441\u0430\u0434\u0438\u0442\u044c\u0441\u044f \u043d\u0430 \u0414\u043a\u0441\u0443\u043d\u0435."},
    {"onderon", "City of Iziz", u8"\u0413\u043e\u0440\u043e\u0434 \u0418\u0437\u0438\u0437", "Reach Onderon.", u8"\u0414\u043e\u0431\u0440\u0430\u0442\u044c\u0441\u044f \u0434\u043e \u041e\u043d\u0434\u0435\u0440\u043e\u043d\u0430."},
    {"korriban", "Dust of the Sith", u8"\u041f\u0435\u043f\u0435\u043b \u0441\u0438\u0442\u0445\u043e\u0432", "Explore Korriban.", u8"\u041f\u043e\u0431\u044b\u0432\u0430\u0442\u044c \u043d\u0430 \u041a\u043e\u0440\u0440\u0438\u0431\u0430\u043d\u0435."},
    {"malachor", "Echoes of war", u8"\u042d\u0445\u043e \u0432\u043e\u0439\u043d\u044b", "Reach Malachor V.", u8"\u0414\u043e\u0431\u0440\u0430\u0442\u044c\u0441\u044f \u0434\u043e \u041c\u0430\u043b\u0430\u043a\u043e\u0440\u0430 V.", true},
    {"lights", "Back online", u8"\u0421\u043d\u043e\u0432\u0430 \u0432 \u044d\u0444\u0438\u0440\u0435", "Restore heat and communications.", u8"\u0412\u0435\u0440\u043d\u0443\u0442\u044c \u0442\u0435\u043f\u043b\u043e \u0438 \u0441\u0432\u044f\u0437\u044c.", false, true},
    {"rescue", "Nobody left behind", u8"\u0421\u0432\u043e\u0438\u0445 \u043d\u0435 \u0431\u0440\u043e\u0441\u0430\u0435\u043c", "Bring the last shuttle home.", u8"\u0412\u0441\u0442\u0440\u0435\u0442\u0438\u0442\u044c \u043f\u043e\u0441\u043b\u0435\u0434\u043d\u0438\u0439 \u0448\u0430\u0442\u0442\u043b.", false, true},
    {"duet", "Tea for two", u8"\u0427\u0430\u0439\u043d\u044b\u0439 \u0434\u0443\u044d\u0442", "Play the tune on the cups.", u8"\u0421\u044b\u0433\u0440\u0430\u0442\u044c \u043c\u0435\u043b\u043e\u0434\u0438\u044e \u043d\u0430 \u043a\u0440\u0443\u0436\u043a\u0430\u0445.", false, true},
    {"guard", "Employee of the year", u8"\u0421\u043e\u0442\u0440\u0443\u0434\u043d\u0438\u043a \u0433\u043e\u0434\u0430", "Put Biscuit in charge of security.", u8"\u0414\u043e\u0432\u0435\u0440\u0438\u0442\u044c \u041f\u0440\u044f\u043d\u0438\u043a\u0443 \u043e\u0445\u0440\u0430\u043d\u0443.", true, true},
    {"chef", "Definitely not food", u8"\u0422\u043e\u0447\u043d\u043e \u043d\u0435 \u0435\u0434\u0430", "Make Biscuit head chef.", u8"\u0421\u0434\u0435\u043b\u0430\u0442\u044c \u041f\u0440\u044f\u043d\u0438\u043a\u0430 \u0448\u0435\u0444\u043e\u043c.", true, true},
    {"santa", "Professional Santa", u8"\u0421\u0430\u043d\u0442\u0430-\u043f\u0440\u043e\u0444\u0438", "Deliver all gifts without a mistake.", u8"\u0420\u0430\u0437\u0434\u0430\u0442\u044c \u043f\u043e\u0434\u0430\u0440\u043a\u0438 \u0431\u0435\u0437 \u043e\u0448\u0438\u0431\u043e\u043a.", false, true},
    {"droid", "Merry Sithmas", u8"\u0421\u0438\u0442\u0445 \u0441 \u043c\u0435\u0448\u043a\u043e\u043c", "Outwit the cleaning droid.", u8"\u041f\u0435\u0440\u0435\u0445\u0438\u0442\u0440\u0438\u0442\u044c \u0443\u0431\u043e\u0440\u0449\u0438\u043a\u0430.", true, true},
    {"snow", "Snow trooper", u8"\u0421\u043d\u0435\u0436\u043d\u044b\u0439 \u0448\u0442\u0443\u0440\u043c\u043e\u0432\u0438\u043a", "Win a snowball match.", u8"\u041f\u043e\u0431\u0435\u0434\u0438\u0442\u044c \u0432 \u0441\u043d\u0435\u0436\u043a\u0430\u0445.", false, true},
    {"studio", "On the air", u8"\u0413\u043e\u0432\u043e\u0440\u0438\u0442 \u0430\u0432\u0430\u043d\u043f\u043e\u0441\u0442", "Prepare the New Year broadcast.", u8"\u041f\u043e\u0434\u0433\u043e\u0442\u043e\u0432\u0438\u0442\u044c \u043f\u0440\u0430\u0437\u0434\u043d\u0438\u0447\u043d\u044b\u0439 \u044d\u0444\u0438\u0440.", false, true},
    {"midnight", "Midnight together", u8"\u041f\u043e\u043b\u043d\u043e\u0447\u044c \u0432\u043c\u0435\u0441\u0442\u0435", "Finish the New Year broadcast.", u8"\u0417\u0430\u0432\u0435\u0440\u0448\u0438\u0442\u044c \u043d\u043e\u0432\u043e\u0433\u043e\u0434\u043d\u0438\u0439 \u044d\u0444\u0438\u0440.", false, true},
    {"echo", "Someone else is here", u8"\u0417\u0434\u0435\u0441\u044c \u043a\u0442\u043e-\u0442\u043e \u0435\u0449\u0451", "Solve Zero Frequency.", u8"\u0420\u0430\u0437\u0433\u0430\u0434\u0430\u0442\u044c \u041d\u0443\u043b\u0435\u0432\u0443\u044e \u0447\u0430\u0441\u0442\u043e\u0442\u0443.", true, true}
};
inline constexpr char prefix[] = "FB_MEDAL_";
inline const Entry *find(std::string_view id) {
    for (const auto &entry : catalogue) if (id == entry.id) return &entry;
    return nullptr;
}
inline bool known(std::string_view id) { return find(id) != nullptr; }
inline bool allowed(std::string_view id, bool event) {
    const auto *entry = find(id);
    return entry && (entry->event == event || id == "crew");
}
// Explicit playable module IDs. Ignore cinematics, test maps and the seasonal outpost.
inline const char *arrival(std::string_view module) {
    static constexpr struct { std::string_view code; const char *id; } areas[] = {
        {"151har","harbinger"},{"152har","harbinger"},{"153har","harbinger"},
        {"201tel","telos"},{"202tel","telos"},{"203tel","telos"},{"204tel","telos"},{"207tel","telos"},{"208tel","telos"},
        {"209tel","telos"},{"220tel","telos"},{"221tel","telos"},{"222tel","telos"},
        {"301nar","nar"},{"302nar","nar"},{"303nar","nar"},{"304nar","nar"},
        {"601dan","dantooine"},{"602dan","dantooine"},{"603dan","dantooine"},{"604dan","dantooine"},
        {"401dxn","dxun"},{"402dxn","dxun"},{"403dxn","dxun"},{"404dxn","dxun"},
        {"501ond","onderon"},{"502ond","onderon"},{"503ond","onderon"},{"504ond","onderon"},
        {"701kor","korriban"},{"702kor","korriban"},{"710kor","korriban"},
        {"901mal","malachor"},{"902mal","malachor"},{"903mal","malachor"},{"904mal","malachor"},
        {"305nar","nar"},{"306nar","nar"},{"351nar","nar"},
        {"605dan","dantooine"},{"610dan","dantooine"},{"650dan","dantooine"},
        {"410dxn","dxun"},{"411dxn","dxun"},
        {"506ond","onderon"},{"511ond","onderon"},{"512ond","onderon"},
        {"711kor","korriban"},
        {"905mal","malachor"},{"906mal","malachor"},{"907mal","malachor"},
    };
    for (const auto &area : areas) if (module == area.code) return area.id;
    return nullptr;
}
inline std::filesystem::path file() {
    // The launcher gives each mode its own working directory. Share only
    // sibling modes of the same OdysseyMP profile. Keep test clients separate.
    std::error_code ec;
    auto p = std::filesystem::current_path(ec);
    if (ec) return {};
    if (p.parent_path().filename() == "OdysseyMP" && (p.filename()=="story" || p.filename()=="free"))
        p = p.parent_path();
    return p / "forcebond-achievements-v1.txt";
}
inline std::set<std::string> read() {
    std::set<std::string> earned;
    std::ifstream input(file());
    for (std::string id; std::getline(input, id);)
        if (known(id)) earned.insert(id);
    return earned;
}
// Only successful first-time writes enter the local HUD queue.
inline std::deque<const Entry *> pending;
inline float elapsed = 0.f;
inline constexpr float duration = 4.f;
inline void advance(float dt) {
    if (!pending.empty() && (elapsed += dt) >= duration) {
        pending.pop_front();
        elapsed = 0.f;
    }
}
inline void unlock(const std::string &id) {
    auto entry = find(id);
    if (!entry || read().count(id)) return;
    std::ofstream out(file(), std::ios::app);
    if (!(out << id << std::endl)) { warn("Cannot save co-op achievement " + id); return; }
    out.close();
    if (!out) { warn("Cannot flush co-op achievement " + id); return; }
    pending.push_back(entry);
    info("Co-op achievement earned: " + id);
    if (!entry->event && id != "crew") {
        const auto earned = read();
        auto has = [&](const char *key) { return earned.count(key) != 0; };
        if (!has("artisan") && has("salvage") && has("build") && has("chem")) unlock("artisan");
        if (!has("infiltrate") && has("locksmith") && has("recover")) unlock("infiltrate");
        if (!has("versatile") && has("cards") && (has("build") || has("chem")) && has("security")) unlock("versatile");
    }
}
} // namespace reone::game::badges

