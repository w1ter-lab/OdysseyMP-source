#ifdef _MSC_VER
#pragma execution_character_set("utf-8")
#endif

/* Copyright (c) 2026 The reone project contributors */

// Co-op chat overlay and ping markers on the in-game HUD (coopchatui.h).
// Text and flat quads only, in the engine's HUD font, so the K1 and K2
// layouts share it and it carries no layout's art.

#include "reone/game/gui/hud.h"
#include "reone/net/steamtransport.h"

#include "reone/game/coopsession.h"
#include "reone/game/pingwheel.h"
#include "reone/game/game.h"
#include "reone/game/hudfont.h"
#include "reone/game/object/camera.h"
#include "reone/game/object/creature.h"
#include "reone/graphics/camera.h"
#include "reone/graphics/context.h"
#include "reone/graphics/font.h"
#include "reone/graphics/texture.h"
#include "reone/resource/provider/textures.h"
#include <glm/gtc/matrix_transform.hpp>
#include "reone/graphics/mesh.h"
#include "reone/graphics/meshregistry.h"
#include "reone/graphics/shaderregistry.h"
#include "reone/graphics/uniforms.h"
#include "reone/resource/provider/fonts.h"
#include "reone/scene/node/camera.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

using namespace reone::graphics;

namespace reone {

namespace game {

namespace {

void drawRect(ServicesView &services, glm::vec2 position, glm::vec2 size, glm::vec4 color) {
    glm::mat4 transform(1.0f);
    transform = glm::translate(transform, glm::vec3(position.x, position.y, 0.0f));
    transform = glm::scale(transform, glm::vec3(size.x, size.y, 1.0f));
    services.graphics.uniforms.setLocals([transform, color](auto &locals) {
        locals.reset();
        locals.model = transform;
        locals.color = color;
    });
    services.graphics.context.useProgram(services.graphics.shaderRegistry.get(ShaderProgramId::mvpColor));
    services.graphics.meshRegistry.get(MeshName::quad).draw(services.graphics.statistic);
}

glm::vec3 colourOf(uint8_t index) {
    auto c = chatColour(index);
    return glm::vec3(c.r, c.g, c.b);
}

} // namespace

float HUD::chatOverlayBottom() const {
    // Above the lowest HUD controls on the left of the screen (K1: the
    // party/menu bar, K2: the action bar), so the line never covers them.
    const auto &options = _game.options().graphics;
    float width = static_cast<float>(options.width);
    float height = static_cast<float>(options.height);
    float bottom = height * 0.82f;
    auto &root = _gui->rootControl();
    const auto &offset = _gui->controlOffset();
    for (auto &child : root.children()) {
        auto &control = child.get();
        if (!control.isVisible()) {
            continue;
        }
        const auto &extent = control.extent();
        float left = static_cast<float>(offset.x + extent.left);
        float top = static_cast<float>(offset.y + extent.top);
        if (extent.width <= 0 || extent.height <= 0 || extent.width > width * 0.9f) {
            continue; // the full-screen frame, if any
        }
        if (left < width * 0.4f && top > height * 0.6f) {
            bottom = std::min(bottom, top);
        }
    }
    return bottom;
}

void HUD::renderCoopChat() {
    auto *coop = _game.coop();
    if (!coop) {
        return;
    }
    const auto &input = _game.chatInput();
    double now = coop->chatNow();
    auto lines = coop->chatLog().visible(now);
    auto pings = coop->pingBoard().active(now);
    auto voice = net::steamVoiceLabels();
    const auto *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
    const bool russian = language && std::string_view(language) == "ru";
    const auto &wheel = pingWheel();
    const bool showWheel = wheel.active(coop, _game.module()) && wheel.open(coop);
    auto command = [russian](net::PingKind kind) {
        static constexpr const char *en[] = {"Cancel", "Go here", "Danger", "Attack", "Loot", "Help", "Defend", "Wait", "Interact"};
        static constexpr const char *ru[] = {"Отмена", "Сюда", "Опасно", "В атаку", "Добыча", "Помогите", "Защита", "Ждите", "Осмотреть"};
        return (russian ? ru : en)[static_cast<unsigned>(kind)];
    };
    const auto &trade = coop->exchangePanel();
    const bool showTrade = trade.visible || (trade.until > now && !trade.pending && trade.view.phase != net::ExchangePhase::Browse);
    auto aid = coop->aidMarkers();
    auto aidNotice = coop->aidNotice();
    if (aid.empty() && !aidNotice && !showTrade && !showWheel && lines.empty() && pings.empty() && !input.isOpen() && voice.empty()) {
        return;
    }
    const auto &options = _game.options().graphics;
    std::string fontResRef(hudFontResRef(_game.isTSL(), options.width));
    if (!_guestListFont) {
        _guestListFont = _services.resource.fonts.get("fb_cyrillic");
        if (!_guestListFont) _guestListFont = _services.resource.fonts.get(fontResRef);
    }
    if (!_guestListFont) {
        return;
    }
    auto &font = *_guestListFont;
    float scale = std::min(options.width / 800.0f, options.height / 600.0f) * options.guiScale * options.guiTextScale;
    float lineHeight = font.height() * scale * 1.2f;
    float pad = 6.0f * scale;
    float left = 12.0f * scale;
    float bottom = chatOverlayBottom() - pad;

    _services.graphics.uniforms.setGlobals([&options](auto &globals) {
        globals.reset();
        globals.projection = glm::ortho(0.0f, static_cast<float>(options.width), static_cast<float>(options.height), 0.0f, 0.0f, 100.0f);
        globals.projectionInv = glm::inverse(globals.projection);
    });

    // Pings: a marker and the sender (and object) over the point.
    std::shared_ptr<graphics::Camera> graphicsCamera;
    if (auto camera = _game.getActiveCamera()) {
        if (auto node = camera->cameraSceneNode()) {
            graphicsCamera = node->camera();
        }
    }

    _services.graphics.context.withBlendMode(BlendMode::Normal, [&]() {
        if (showTrade) {
            using Phase = net::ExchangePhase;
            const auto &v = trade.view;
            const float u = std::min(options.width/800.f, options.height/540.f);
            const float x = options.width/2.f, y = options.height/2.f;
            const glm::vec4 gold(1,.83f,.52f,1), teal(.25f,.94f,.81f,1), white(.9f,.96f,.95f,1);
            auto box = [&](float dx,float dy,float w,float h,glm::vec4 color) {
                drawRect(_services,{x+dx*u,y+dy*u},{w*u,h*u},color);
            };
            auto line = [&](const std::string &text,float dx,float dy,float size,float width,glm::vec4 color) {
                float fs = std::min(size*u/font.height(), width*u/std::max(1.f,font.measure(text,1.f)));
                font.render(text,{x+dx*u,y+dy*u,0},color,TextGravity::RightCenter,fs);
            };
            auto icon = [&](const net::ExchangeRow &row,float dx,float dy,float size) {
                if (row.icon.empty()) return;
                auto tex = _services.resource.textures.get(row.icon,TextureUsage::GUI);
                if (!tex) return;
                _services.graphics.context.bindTexture(*tex);
                auto m = glm::translate(glm::mat4(1.f),glm::vec3(x+dx*u,y+(dy-size*.5f)*u,0.f));
                m = glm::scale(m,glm::vec3(size*u,size*u,1.f));
                _services.graphics.uniforms.setLocals([m](auto &locals){locals.reset(); locals.model=m;});
                _services.graphics.context.useProgram(_services.graphics.shaderRegistry.get(ShaderProgramId::mvpTexture));
                _services.graphics.meshRegistry.get(MeshName::quad).draw(_services.graphics.statistic);
            };
            auto buttons = [&]() {
                for (auto &b : coop->exchangeButtons(russian)) {
                    const bool hot = trade.hover==b.id();
                    const auto edge = hot ? gold : glm::vec4(.11f,.48f,.42f,1);
                    float top = b.y-b.height*.5f;
                    if (b.label.empty()) {
                        if (hot) {
                            box(b.x,top,2,b.height,gold);
                            box(b.x,top+b.height-1,b.width,1,gold);
                        }
                        continue;
                    }
                    box(b.x,top,b.width,b.height,edge);
                    box(b.x+1,top+1,b.width-2,b.height-2,hot?glm::vec4(.08f,.32f,.27f,1):glm::vec4(.025f,.14f,.14f,1));
                    float width = std::min(float(b.width-6),font.measure(b.label,1.f)*14/font.height());
                    line(b.label,b.x+(b.width-width)*.5f,b.y,14,b.width-6,hot?gold:teal);
                }
            };
            const auto &history = coop->exchangeHistory();
            const bool reading = trade.visible && trade.receipt >= 0;
            const bool receipt = !trade.visible && v.phase == Phase::Done && !v.partner.empty();
            if (trade.visible && trade.inspecting >= 0 && size_t(trade.inspecting) < v.incoming.size()) {
                auto &row = v.incoming.at(trade.inspecting);
                box(-307,-157,614,314,{.05f,.52f,.45f,1});
                box(-305,-155,610,310,{.008f,.047f,.055f,.99f});
                line((russian ? "ОСМОТР   /   " : "INSPECT   /   ")+v.partner,-280,-133,16,430,teal);
                line(std::to_string(trade.inspecting+1)+" / "+std::to_string(v.incoming.size()),213,-133,16,68,white);
                box(-285,-113,570,1,{.1f,.42f,.39f,1});
                icon(row,-280,-94,32);
                line(row.label,-240,-93,19,518,gold);
                using Fit = net::ExchangeFit;
                if (trade.comparing) {
                    const glm::vec4 gain(.38f,1.f,.56f,1), loss(1.f,.48f,.42f,1);
                    const bool fits = row.fit == Fit::Fits;
                    const char *status = russian ? "Можно экипировать" : "Can equip";
                    switch (row.fit) {
                    case Fit::MissingFeat: status = russian ? "Нельзя экипировать — не хватает навыка" : "Cannot equip — missing required feat"; break;
                    case Fit::Body: status = russian ? "Нельзя экипировать — не подходит персонажу" : "Cannot equip — character type restricted"; break;
                    case Fit::Restricted: status = russian ? "Экипировка запрещена" : "Cannot equip this item"; break;
                    case Fit::Incompatible: status = russian ? "Несовместимо с текущим снаряжением" : "Incompatible with current gear"; break;
                    case Fit::ClearsOffHand: status = russian ? "При экипировке освободится вторая рука" : "Equipping clears your off hand"; break;
                    default: break;
                    }
                    line(status,-280,-67,16,558,fits?gain:row.fit==Fit::ClearsOffHand?gold:loss);
                    line((russian ? "Сейчас   /   " : "Equipped   /   ") + (row.equippedName.empty() ?
                        std::string(russian ? "Пустая ячейка" : "Empty slot") : row.equippedName),-280,-44,16,558,white);
                    box(-280,-27,556,1,{.1f,.42f,.39f,1});
                    static constexpr const char *en[] = {"Defense","Attack","Blaster deflection","Min damage","Max damage","Strength","Dexterity","Constitution","Intelligence","Wisdom","Charisma","Fortitude","Reflex","Will"};
                    static constexpr const char *ru[] = {"Защита","Атака","Отражение выстрелов","Мин. урон","Макс. урон","Сила","Ловкость","Телосложение","Интеллект","Мудрость","Харизма","Стойкость","Реакция","Воля"};
                    int shown = 0;
                    for (size_t j=0; j<row.bonusDelta.size(); ++j) {
                        auto delta = row.bonusDelta[j];
                        if (!delta) continue;
                        const float dx = shown < 7 ? -280.f : 14.f, dy = -13.f + 16.f*(shown%7);
                        line(russian?ru[j]:en[j],dx,dy,15,186,white);
                        line((delta>0?"+":"")+std::to_string(delta),dx+195,dy,16,65,delta>0?gain:loss);
                        ++shown;
                    }
                    if (!shown) line(russian ? "Базовые бонусы совпадают. Другие свойства — Tab." : "No change to core bonuses. Tab for other properties.",-280,18,16,548,white);
                } else {
                if (row.details.empty()) line(russian ? "Нет описания" : "No description available",-280,-52,16,554,white);
                for (int i=0; i<8 && 8*trade.detailPage+i<int(row.details.size()); ++i) {
                    auto &s = row.details[8*trade.detailPage+i];
                    line(s,-280,-62+i*20,16,556,(s=="Description" || s=="Описание" || (!s.empty() && s.back()==':'))?teal:white);
                }
                }
                box(-285,97,570,1,{.1f,.42f,.39f,1});
                buttons();
                if (!trade.comparing && row.details.size()>8)
                    line((russian ? "Стр. " : "Page ")+std::to_string(trade.detailPage+1)+" / "+std::to_string((row.details.size()+7)/8),-105,139,14,124,teal);
                return;
            }
            if (reading || receipt) {
                const float top = reading ? -116.f : -174.f;
                const float height = reading ? 232.f : 168.f;
                box(-270,top,540,height,{.07f,.47f,.4f,1});
                box(-269,top+1,538,height-2,{.008f,.047f,.055f,.98f});
                if (reading) {
                    line(russian ? "ИСТОРИЯ   /   Текущая сессия" : "TRADE HISTORY   /   This session",-250,top+21,17,370,gold);
                    if (!history.empty())
                        line(std::to_string(trade.receipt+1)+" / "+std::to_string(history.size()),175,top+21,16,75,white);
                    else line(russian ? "Завершённых обменов пока нет" : "No completed trades yet",-250,top+95,16,490,white);
                    box(-250,top+190,500,1,{.1f,.42f,.39f,1});
                    buttons();
                }
                if (!reading || !history.empty()) {
                    const auto &entry = reading ? history.at(trade.receipt) : v;
                    float header = top + (reading ? 53.f : 21.f);
                    line((russian ? "Обмен завершён   /   " : "Trade complete   /   ")+entry.partner,-250,header,16,340,reading?white:gold);
                    line((russian ? "Баланс   " : "Balance   ")+std::to_string(entry.wallet),105,header,14,145,white);
                    box(-250,header+17,500,1,{.1f,.42f,.39f,1});
                    box(0,header+27,1,86,{.1f,.42f,.39f,1});
                    auto column = [&](float dx,const char *label,uint32_t amount,const auto &rows,glm::vec4 color) {
                        line(std::string(label)+"   "+std::to_string(amount)+" cr",dx,header+38,16,235,color);
                        for (int i=0; i<int(rows.size()) && i<3; ++i) {
                            icon(rows[i],dx,header+62+21*i,20);
                            line(rows[i].label,dx+24,header+62+21*i,15,211,white);
                        }
                    };
                    column(-250,russian ? "Получено" : "Received",entry.theirs,entry.incoming,teal);
                    column(15,russian ? "Передано" : "Sent",entry.mine,entry.rows,gold);
                    if (!reading) line(russian ? keyName(_game.keymap().keyFor(KeyAction::CoopTrade)) + "   /   Tab    История обменов" : keyName(_game.keymap().keyFor(KeyAction::CoopTrade)) + "   /   Tab    Trade history",-250,top+148,13,485,teal);
                }
                if (reading) return;
            } else if (trade.invited(now)) {
                box(-190,-185,380,64,{.06f,.46f,.4f,1});
                box(-189,-184,378,62,{.01f,.06f,.07f,.98f});
                line((russian ? "Предлагает обмен   /   " : "Trade request   /   ")+v.partner,-174,-168,16,348,teal);
                buttons();
            } else if (!trade.visible) {
                std::string note;
                if (v.phase == Phase::Done) note = russian ? "Обмен завершён" : "Trade complete";
                else if (v.phase == Phase::Cancelled) note = russian ? "Обмен отменён" : "Trade cancelled";
                else if (v.phase == Phase::Unavailable) note = russian ? "Для обмена подойдите к игроку вне боя" : "Move near another player outside combat";
                else note = (russian ? keyName(_game.keymap().keyFor(KeyAction::CoopTrade)) + "   Обмен   /   " : keyName(_game.keymap().keyFor(KeyAction::CoopTrade)) + "   Trade   /   ") + v.partner;
                box(-190,-167,380,28,{.01f,.06f,.07f,.96f});
                line(note,-174,-153,16,348,teal);
            } else {
                const bool browse = v.phase == Phase::Browse;
                const bool review = v.phase == Phase::Review;
                box(-307,-157,614,314,{.05f,.52f,.45f,1});
                box(-305,-155,610,310,{.008f,.047f,.055f,.99f});
                box(-285,-111,570,1,{.1f,.42f,.39f,1});
                line(browse ? (russian ? "ОБМЕН   /   Игроки рядом" : "TRADE   /   Nearby players") :
                    (russian ? "ОБМЕН   /   " : "TRADE   /   ") + v.partner, -282,-133,19,388,gold);
                if (!browse) {
                    line((russian ? "Баланс   " : "Balance   ")+std::to_string(v.wallet),126,-133,15,155,white);
                    box(0,-95,1,175,{.11f,.35f,.31f,1});
                    line((russian ? "Отдаёте    " : "You give    ")+std::to_string(trade.outgoing())+" cr",-280,-86,16,256,trade.overBudget()?gold:teal);
                    if (review && !trade.invalidBalance())
                        line((russian ? "После обмена   " : "Balance after trade   ")+std::to_string(trade.projected())+" cr",20,42,16,254,gold);
                    line((russian ? "Получаете    " : "You receive    ")+std::to_string(v.theirs)+" cr",20,-86,16,256,teal);
                    for (int i=0; i<int(v.incoming.size()); ++i) {
                        icon(v.incoming[i],20,-55+23*i,22);
                        line(v.incoming[i].label,46,-55+23*i,16,228,white);
                    }
                }
                if (browse && v.rows.empty())
                    line(russian ? "Для обмена подойдите к игроку вне боя" : "Move near another player outside combat",-278,-65,16,540,white);
                if (!browse && v.rows.empty())
                    line(v.locked ? (russian ? "Без предметов" : "No items") :
                         (!trade.catalog.empty() ? (russian ? "Ничего не найдено" : "No matching items") :
                          (russian ? "Нет доступных предметов" : "No eligible items")),-278,-55,14,254,white);
                int first = trade.firstRow;
                for (int i=first; i<std::min(first+6,int(v.rows.size())); ++i) {
                    auto &row = v.rows[i];
                    auto pick = std::find_if(trade.selected.begin(), trade.selected.end(), [&](auto item) { return item.id == row.id; });
                    bool selected = v.locked || pick != trade.selected.end();
                    float pos = (browse?-83:-55)+23*(i-first);
                    if (i==trade.cursor && !v.locked) box(-285,pos-11,270,22,{.05f,.25f,.23f,1});
                    if (!browse) icon(row,-281,pos,22);
                    if (!v.locked && !browse) {
                        auto count = pick == trade.selected.end() ? 0 : pick->quantity;
                        auto name = row.label.substr(0,row.label.rfind("  x"));
                        line(name,-255,pos,16,158,selected?gold:white);
                        box(-92,pos-10,74,20,{.035f,.19f,.17f,1});
                        line(std::to_string(count)+"/"+std::to_string(row.quantity),-87,pos,15,70,selected?gold:teal);
                    } else line(row.label,browse?-279:-255,pos,16,browse?259:235,selected?gold:white);
                }
                if (!v.locked && v.rows.size()>6)
                    line(std::to_string(trade.cursor+1)+" / "+std::to_string(v.rows.size()),-278,78,13,150,teal);
                box(-285,91,570,1,{.1f,.42f,.39f,1});
                if (!v.incoming.empty() && !trade.editingStack)
                    line(russian ? "Осмотр   Клик по предмету / I" : "Inspect   Click an item / I",20,74,15,252,gold);
                buttons();
                if (trade.creditPad) {
                    line(trade.invalidBalance() ? (russian ? "Проверьте баланс" : "Check your balance") :
                         (russian ? "Кредиты   " : "Credits   ")+std::to_string(trade.credits),-280,109,16,545,gold);
                    return;
                }
                if (trade.editingStack) {
                    const auto &row = v.rows.at(trade.cursor);
                    const bool excess = trade.draftCount > row.quantity;
                    const std::string number = trade.draftCount < 0 ? "_" : std::to_string(trade.draftCount);
                    line((russian ? "Количество   " : "Quantity   ") + number + " / " + std::to_string(row.quantity),
                         -280,110,17,220,excess?gold:teal);
                    line(excess ? (russian ? "В стопке меньше предметов" : "Not enough items in this stack") :
                         (russian ? "Цифры   Ввод     0   Снять выбор" : "Digits   Type amount     0   Clear selection"),
                         -45,110,15,325,excess?gold:white);
                    return;
                }
                std::string action;
                if (browse) {
                    action = russian ? "Tab   История обменов" : "Tab   Trade history";
                    if (!v.rows.empty()) action += russian ? "       Вверх / вниз   Выбор     Enter   Пригласить" : "       Up / Down   Select     Enter   Invite";
                }
                else if (trade.overBudget()) action = v.locked
                    ? (russian ? "Недостаточно кредитов. Отмените обмен." : "Insufficient credits. Cancel the trade.")
                    : (russian ? "Недостаточно кредитов. Исправьте сумму клавишей Backspace." : "Insufficient credits. Use Backspace to correct the amount.");
                else if (trade.invalidBalance()) action = russian ? "Превышен лимит баланса. Отмените обмен." : "Balance limit exceeded. Cancel the trade.";
                else if (review && !v.accepted) action = russian ? "Проверьте оба предложения перед подтверждением" : "Check both offers before confirming";
                else if (v.locked) action = russian ? "Ожидание напарника" : "Waiting for partner";
                else if (trade.stackLimit()) action = russian ? "Уже выбраны 3 стопки. Снимите одну, чтобы добавить другую." : "3 stacks selected. Clear one before adding another.";
                else if (v.rows.empty()) action = russian ? "Цифры / Backspace   Кредиты" : "Digits / Backspace   Credits";
                else action = russian ? "Нажмите на предмет, чтобы выбрать всё, или на число, чтобы указать количество" : "Click an item to toggle the full stack or click its count to enter a quantity.";
                if (trade.searching) action = russian ? "Введите название. Enter или Esc — закончить ввод." : "Type an item name. Enter or Esc finishes typing.";
                else if (!v.locked && !browse && !trade.selected.empty() && (!trade.query.empty() || trade.category))
                    action = (russian ? "Выбрано стопок с учётом скрытых: " : "Selected stacks including hidden items: ")+std::to_string(trade.selected.size());
                line(action,-280,110,15,560,white);
                if (!browse && !v.locked && !trade.catalog.empty() && !trade.pending) {
                    const bool hot = trade.dragging && trade.overDrop();
                    box(15,12,268,46,hot?gold:glm::vec4(.1f,.42f,.39f,1));
                    box(16,13,266,44,hot?glm::vec4(.09f,.29f,.22f,1):glm::vec4(.014f,.1f,.1f,1));
                    line(russian?"Перетащите сюда":"Drop item here",26,26,15,246,hot?gold:teal);
                    line((russian?"Ваше предложение   ":"Your offer   ")+std::to_string(trade.selected.size())+" / 3",26,45,14,244,white);
                }
                if (trade.dragging && size_t(trade.dragRow)<v.rows.size()) {
                    auto &row = v.rows[trade.dragRow];
                    float dx = std::clamp(trade.dragX+10.f,-365.f,144.f);
                    float dy = std::clamp(trade.dragY-19.f,-244.f,244.f);
                    box(dx,dy-16,225,32,{.02f,.14f,.14f,1});
                    icon(row,dx+3,dy,27);
                    line(row.label,dx+34,dy,15,184,gold);
                } else if (trade.hover >= 0 && !trade.pending) {
                    using Key = CoopSession::ExchangeKey;
                    for (auto &button : coop->exchangeButtons(russian)) {
                        if (button.id()!=trade.hover) continue;
                        const bool incoming = button.action==Key::Preview;
                        if (!incoming && button.action!=Key::Stack && button.action!=Key::Count) break;
                        auto &row = (incoming?v.incoming:v.rows).at(button.index);
                        box(-265,161,530,85,{.08f,.42f,.38f,1});
                        box(-264,162,528,83,{.008f,.047f,.055f,1});
                        icon(row,-254,183,30);
                        line(row.label,-218,181,17,470,gold);
                        int n=0;
                        for (auto &detail : row.details) {
                            if (detail.empty() || detail=="Description" || detail=="Описание") continue;
                            line(detail,-249,204+17*n,15,496,white);
                            if (++n==2) break;
                        }
                        if (!n) line(incoming?(russian?"Нажмите для осмотра":"Click to inspect"):
                            (russian?"Нажмите на число для выбора количества":"Click the count to set quantity"),-249,211,15,495,teal);
                        break;
                    }
                }
                return;
            }
        }
        if (aidNotice) {
            const char *text = nullptr;
            switch (*aidNotice) {
            case net::AidResult::NoMedpac: text = russian ? "Нужна аптечка" : "Medpac required"; break;
            case net::AidResult::NoKit: text = russian ? "Нужен ремонтный комплект" : "Repair kit required"; break;
            case net::AidResult::Blocked: text = russian ? "Не удаётся оказать помощь" : "Cannot assist here"; break;
            case net::AidResult::Busy: text = russian ? "Помощь уже оказывают" : "Already receiving aid"; break;
            case net::AidResult::Interrupted: text = russian ? "Помощь прервана" : "Aid interrupted"; break;
            case net::AidResult::Raised: text = russian ? "Союзник снова в строю" : "Back in action"; break;
            default: break;
            }
            if (text) {
                float fs = 15.f * std::min(options.width,options.height) / (540.f * font.height());
                float w = font.measure(text,fs) + 2*pad;
                glm::vec2 p(options.width*.5f,options.height*.72f);
                drawRect(_services,{p.x-w*.5f,p.y-font.height()*fs},{w,2*font.height()*fs},{.01f,.05f,.06f,.94f});
                font.render(text,glm::vec3(p,0),{1,.85f,.55f,1},TextGravity::CenterCenter,fs);
            }
        }
        if (graphicsCamera && !showWheel && !aid.empty()) {
            float u = std::min(options.width/800.f,options.height/540.f);
            for (auto &marker : aid) {
                auto p = marker.target->position() + glm::vec3(0,0,.92f);
                auto clip = graphicsCamera->projection()*graphicsCamera->view()*glm::vec4(p,1);
                glm::vec2 at(options.width*.5f,options.height*.64f);
                std::string label;
                if (!marker.own) {
                    if (clip.w <= .001f || std::abs(clip.x)>clip.w || std::abs(clip.y)>clip.w) {
                        if (!marker.nearest && !marker.helping) continue;
                        at = {options.width*.5f,options.height*.57f};
                    } else at = {(1+clip.x/clip.w)*options.width*.5f,(1-clip.y/clip.w)*options.height*.5f};
                }
                if (marker.percent >= 0) {
                    label = marker.helping ? (russian ? keyName(_game.keymap().keyFor(KeyAction::CoopAid)) + "   Прервать" : keyName(_game.keymap().keyFor(KeyAction::CoopAid)) + "   Cancel aid") :
                                             (russian ? "Оказание помощи" : "Receiving aid");
                    label += "   " + std::to_string(marker.percent) + "%";
                } else if (marker.own) label = russian ? "Вы ранены. Ждите помощи" : "Downed   /   Awaiting help";
                else if (marker.nearest) {
                    auto body = std::dynamic_pointer_cast<Creature>(marker.target);
                    label = body && body->racialType()==RacialType::Droid ?
                        (russian ? keyName(_game.keymap().keyFor(KeyAction::CoopAid)) + "   Починить" : keyName(_game.keymap().keyFor(KeyAction::CoopAid)) + "   Repair") : (russian ? keyName(_game.keymap().keyFor(KeyAction::CoopAid)) + "   Поднять" : keyName(_game.keymap().keyFor(KeyAction::CoopAid)) + "   Revive");
                } else label = (russian ? "Нужна помощь   " : "Downed   ") +
                    std::to_string(int(std::ceil(marker.distance))) + (russian ? " м" : " m");
                float fs = 15*u/font.height();
                float w = font.measure(label,fs)+26*u;
                at.x = std::clamp(at.x,w*.5f,options.width-w*.5f);
                at.y = std::clamp(at.y,32*u,options.height-77*u);
                glm::vec4 color = marker.percent>=0 ? glm::vec4(.22f,1,.76f,1) : glm::vec4(1,.66f,.4f,1);
                drawRect(_services,{at.x-w*.5f,at.y-13*u},{w,26*u},{.01f,.05f,.06f,.94f});
                drawRect(_services,{at.x-w*.5f,at.y-13*u},{3*u,26*u},color);
                if (marker.percent>=0) drawRect(_services,{at.x-w*.5f,at.y+11*u},{w*marker.percent/100.f,3*u},color);
                font.render(label,glm::vec3(at,0),color,TextGravity::CenterCenter,fs);
            }
        }
        if (showWheel) {
            auto center = wheel.center(options.width, options.height);
            auto chosen = wheel.choice(_game.cursorPosition(), options.width, options.height);
            float unit = std::min(options.width, options.height) / 540.0f;
            for (int i = 0; i <= 8; ++i) {
                auto kind = static_cast<net::PingKind>(i);
                auto text = command(kind);
                float angle = (i - 1) * 0.7853981634f;
                auto pos = center + glm::vec2(std::sin(angle), -std::cos(angle)) * (i ? 99.f * unit : 0.f);
                bool selected = kind == chosen;
                glm::vec2 size(89.f * unit, 25.f * unit);
                auto at = pos - size * 0.5f;
                drawRect(_services, at - glm::vec2(unit), size + glm::vec2(2 * unit),
                         selected ? glm::vec4(1,.82f,.42f,1) : glm::vec4(.1f,.57f,.51f,.95f));
                drawRect(_services, at, size, selected ? glm::vec4(.04f,.25f,.22f,1) : glm::vec4(.01f,.06f,.07f,.96f));
                float fs = std::min(14.f * unit / font.height(), 81.f * unit / std::max(1.f, font.measure(text, 1.f)));
                font.render(text, glm::vec3(pos,0), selected ? glm::vec4(1,.86f,.55f,1) : glm::vec4(.83f,1,.97f,1), TextGravity::CenterCenter, fs);
            }
        }
        if (graphicsCamera && !showWheel) {
            glm::vec4 viewport(0.0f, 0.0f, 1.0f, 1.0f);
            const auto leader = _game.party().getLeader();
            const auto origin = leader ? leader->position() : graphicsCamera->position();
            const float pingScale = std::max(scale, 13.f * std::min(options.width, options.height) / (540.f * font.height()));
            const float row = font.height() * pingScale * 1.4f;
            std::vector<glm::vec3> labels;
            auto place = [&](float x, float y, float halfWidth) {
                y = std::clamp(y, row, options.height - 2.f * row);
                const float initial = y;
                for (int i = 0; i < 17; ++i) {
                    float test = initial + (i % 2 ? 1 : -1) * ((i+1)/2) * (row + 2);
                    if (test < row || test > options.height - row) continue;
                    if (std::none_of(labels.begin(), labels.end(), [&](auto p) {
                        return std::abs(test-p.y) < row+1 && std::abs(x-p.x) < halfWidth+p.z;
                    })) { y = test; break; }
                }
                labels.emplace_back(x, y, halfWidth);
                return y;
            };
            for (const auto &shown : pings) {
                const auto &marker = *shown.marker;
                glm::vec3 position(marker.position.x, marker.position.y, marker.position.z);
                const bool behind = glm::dot(graphicsCamera->forward(), position - graphicsCamera->position()) <= 0.0f;
                glm::vec3 ground = glm::project(position, graphicsCamera->view(), graphicsCamera->projection(), viewport);
                glm::vec3 above = glm::project(position + glm::vec3(0.0f, 0.0f, 1.8f), graphicsCamera->view(), graphicsCamera->projection(), viewport);
                glm::vec2 base(ground.x * options.width, (1.0f - ground.y) * options.height);
                glm::vec2 top(above.x * options.width, (1.0f - above.y) * options.height);
                glm::vec3 colour = colourOf(marker.colour);
                float alpha = shown.alpha;
                const int distance = static_cast<int>(std::round(glm::length(position - origin)));
                std::string label = marker.targetName.empty() ? marker.name : marker.targetName + "  (" + marker.name + ")";
                if (marker.kind != net::PingKind::Point) {
                    label = std::string(command(marker.kind)) + "  /  " + marker.name;
                    if (marker.kind == net::PingKind::Danger || marker.kind == net::PingKind::Attack)
                        colour = {1.0f, 0.42f, 0.28f};
                    else if (marker.kind == net::PingKind::Help) colour = {0.35f, 1.0f, 0.63f};
                }
                label += "  " + std::to_string(distance) + " m";
                if (behind || !std::isfinite(base.x) || !std::isfinite(base.y) ||
                    base.x < 0 || base.x > options.width || base.y < 0 || base.y > options.height) {
                    const glm::vec2 center(options.width * 0.5f, options.height * 0.5f);
                    glm::vec2 direction = (base - center) / center;
                    if (behind) direction = -direction;
                    if (!std::isfinite(direction.x) || !std::isfinite(direction.y) ||
                        glm::length(direction) < 0.001f) {
                        direction = {0.0f, 1.0f};
                    }
                    std::string markerLabel = (std::abs(direction.x) > std::abs(direction.y)
                        ? (direction.x < 0 ? "< " : "> ") : (direction.y < 0 ? "^ " : "v ")) + label;
                    const float markerScale = std::min(pingScale, (options.width - 6.0f * pad) /
                        std::max(1.0f, font.measure(markerLabel, 1.0f)));
                    const float halfWidth = font.measure(markerLabel, markerScale) * 0.5f + pad;
                    direction /= std::max(std::abs(direction.x), std::abs(direction.y));
                    glm::vec2 anchor = center + direction * glm::max(
                        center - glm::vec2(halfWidth + pad, lineHeight + 3.0f * pad), glm::vec2(0.0f));
                    anchor.y = place(anchor.x, anchor.y, halfWidth);
                    drawRect(_services, {anchor.x - halfWidth, anchor.y - row * 0.5f},
                             {halfWidth * 2.0f, row}, glm::vec4(0.0f, 0.0f, 0.0f, 0.65f * alpha));
                    font.render(markerLabel, glm::vec3(anchor, 0.0f), glm::vec4(colour, alpha),
                                TextGravity::CenterCenter, markerScale);
                    continue;
                }
                // A pulsing ring on the ground (a square frame) and a stem up to the label.
                float pulse = 0.5f + 0.5f * static_cast<float>(std::sin(now * 6.0));
                float ring = (10.0f + 4.0f * pulse) * scale;
                float t = 2.0f * scale;
                glm::vec4 c(colour, alpha);
                drawRect(_services, {base.x - ring, base.y - ring}, {2.0f * ring, t}, c);
                drawRect(_services, {base.x - ring, base.y + ring - t}, {2.0f * ring, t}, c);
                drawRect(_services, {base.x - ring, base.y - ring}, {t, 2.0f * ring}, c);
                drawRect(_services, {base.x + ring - t, base.y - ring}, {t, 2.0f * ring}, c);
                float stemTop = std::min(top.y, base.y - ring);
                drawRect(_services, {base.x - t * 0.5f, stemTop}, {t, std::max(0.0f, base.y - ring - stemTop)}, glm::vec4(colour, alpha * 0.8f));
                const float labelScale = std::min(pingScale, (options.width - 6.0f * pad) /
                    std::max(1.0f, font.measure(label, 1.0f)));
                float labelWidth = font.measure(label, labelScale);
                // Keep the label on screen when the point is near an edge.
                float labelX = std::clamp(top.x, labelWidth * 0.5f + 2.0f * pad, static_cast<float>(options.width) - labelWidth * 0.5f - 2.0f * pad);
                float labelY = place(labelX, stemTop - row * 1.55f, labelWidth * .5f + pad);
                drawRect(_services, {labelX - labelWidth * 0.5f - pad, labelY - row * .5f}, {labelWidth + 2.0f * pad, row},
                         glm::vec4(0.0f, 0.0f, 0.0f, 0.55f * alpha));
                font.render(label, glm::vec3(labelX, labelY, 0.0f), glm::vec4(colour, alpha), TextGravity::CenterCenter, labelScale);
            }
        }

        // Independent rows: local microphone and every remote speaker never overlap.
        float voiceScale = std::max(scale, 0.75f);
        float voiceY = 100.0f * voiceScale;
        for (auto speaker : voice) {
            if (russian) {
                for (const auto &[suffix, translation] : {
                         std::pair<std::string_view, std::string_view>{"MIC LOCKED", "МИКРОФОН ЗАКРЕПЛЁН"},
                         {"MIC ACTIVE", "МИКРОФОН ВКЛЮЧЁН"}, {" · speaking", " · говорит"}}) {
                    if (speaker.size() >= suffix.size() && speaker.compare(speaker.size() - suffix.size(), suffix.size(), suffix) == 0) {
                        speaker.replace(speaker.size() - suffix.size(), suffix.size(), translation);
                        break;
                    }
                }
            }
            float w = std::min(font.measure(speaker, voiceScale) + 16.0f * voiceScale, options.width * 0.45f);
            float h = font.height() * voiceScale + 12.0f * voiceScale;
            float x = options.width - w - 16.0f * voiceScale;
            drawRect(_services, {x, voiceY}, {w, h}, glm::vec4(0.025f, 0.075f, 0.08f, 0.92f));
            drawRect(_services, {x, voiceY}, {2.0f * voiceScale, h}, glm::vec4(0.2f, 0.82f, 0.7f, 1.0f));
            font.render(speaker, glm::vec3(x + 8.0f * voiceScale, voiceY + 6.0f * voiceScale, 0.0f), glm::vec4(0.4f, 0.95f, 0.8f, 1.0f), TextGravity::RightBottom, voiceScale);
            voiceY += h + 4.0f * voiceScale;
        }

        // The input line at the bottom, the messages above it.
        float y = bottom;
        if (input.isOpen()) {
            std::string prompt = russian ? "Чат: " : "Say: ";
            std::string text = input.text() + "_";
            float width = std::max(360.0f * scale, font.measure(prompt + text, scale) + 2.0f * pad);
            drawRect(_services, {left - pad, y - lineHeight}, {width, lineHeight}, glm::vec4(0.0f, 0.0f, 0.0f, 0.65f));
            float baseline = y - lineHeight * 0.5f;
            font.render(prompt, glm::vec3(left, baseline, 0.0f), glm::vec4(0.75f, 0.85f, 1.0f, 1.0f), TextGravity::RightCenter, scale);
            font.render(text, glm::vec3(left + font.measure(prompt, scale), baseline, 0.0f), glm::vec4(1.0f), TextGravity::RightCenter, scale);
            y -= lineHeight + pad * 0.5f;
        }
        for (auto it = lines.rbegin(); it != lines.rend(); ++it) {
            const auto &line = *it->line;
            float alpha = it->alpha;
            std::string name = line.name + (line.channel == net::ChatChannel::Team ?
                (russian ? " [группа]: " : " [team]: ") : ": ");
            float nameWidth = font.measure(name, scale);
            float textWidth = font.measure(line.text, scale);
            drawRect(_services, {left - pad, y - lineHeight}, {nameWidth + textWidth + 2.0f * pad, lineHeight}, glm::vec4(0.0f, 0.0f, 0.0f, 0.45f * alpha));
            float baseline = y - lineHeight * 0.5f;
            font.render(name, glm::vec3(left, baseline, 0.0f), glm::vec4(colourOf(line.colour), alpha), TextGravity::RightCenter, scale);
            font.render(line.text, glm::vec3(left + nameWidth, baseline, 0.0f), glm::vec4(0.95f, 0.95f, 0.9f, alpha), TextGravity::RightCenter, scale);
            y -= lineHeight;
        }
    });
}

} // namespace game

} // namespace reone
