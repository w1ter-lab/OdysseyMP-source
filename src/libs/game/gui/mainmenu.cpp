/*
 * Copyright (c) 2020-2023 The reone project contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "reone/game/gui/mainmenu.h"
#include "reone/game/achievements.h"
#include "reone/graphics/font.h"
#include "reone/input/event.h"

#include "reone/audio/mixer.h"
#include "reone/game/di/services.h"
#include "reone/game/game.h"
#include "reone/game/party.h"
#include "reone/game/object/creature.h"
#include "reone/game/types.h"
#include "reone/graphics/di/services.h"
#include "reone/graphics/model.h"
#include "reone/gui/sceneinitializer.h"
#include "reone/resource/provider/models.h"
#include "reone/resource/provider/textures.h"
#include "reone/scene/di/services.h"
#include "reone/scene/graphs.h"
#include "reone/scene/node/camera.h"
#include "reone/scene/types.h"
#include "reone/system/logutil.h"
#include "reone/system/randomutil.h"
#include "reone/game/usersettings.h"
#include "reone/graphics/context.h"
#include "reone/graphics/mesh.h"
#include "reone/graphics/meshregistry.h"
#include "reone/graphics/shaderregistry.h"
#include "reone/graphics/uniforms.h"
#include "reone/gui/di/services.h"
#include "reone/resource/2da.h"
#include "reone/resource/di/services.h"
#include "reone/resource/provider/2das.h"
#include "reone/resource/provider/audioclips.h"
#include "reone/resource/parser/gff/gui.h"
#include "reone/resource/provider/gffs.h"

#include <boost/algorithm/string.hpp>

#include <array>
#include <fstream>
#include <cstdlib>
#include "reone/resource/provider/fonts.h"

using namespace reone::audio;

using namespace reone::graphics;
using namespace reone::gui;
using namespace reone::resource;
using namespace reone::scene;

namespace reone {

namespace game {

static constexpr float kKotorModelSize = 1.4f;

MainMenu::MainMenu(Game &game, ServicesView &services) :
    GameGUI(game, services),
    _optionsPanels(game, services) {

    if (_game.isTSL()) {
        _resRef = "mainmenu8x6_p";
        _musicResRef = "mus_sion";
    } else {
        _resRef = "mainmenu16x12";
        _musicResRef = "mus_theme_cult";
    }
}

static HudPresentationServices themePresentation(Game &game, ServicesView &services, MenuTheme theme) {
    if (theme == MenuTheme::K2 && services.gui.k2Guis && services.gui.k2Resources) {
        return {GameID::TSL, *services.gui.k2Guis, *services.gui.k2Resources};
    }
    return {game.gameId(), services.gui.guis, services.resource};
}

MainMenu::MainMenu(Game &game, ServicesView &services, MenuTheme theme) :
    GameGUI(game, services, themePresentation(game, services, theme)),
    _optionsPanels(game, services),
    _theme(isTSL() ? MenuTheme::K2 : MenuTheme::K1) {

    // The theme is the whole main-menu presentation of one game: layout,
    // stage, logo and music. K2's music needs the K2 scene set.
    _resRef = isTSL() ? "mainmenu8x6_p" : "mainmenu16x12";
    _musicResRef = isTSL() && _services.gui.k2SceneResources ? "mus_sion" : "mus_theme_cult";
}

resource::IAudioClips *MainMenu::musicClips() const {
    if (_theme == MenuTheme::K2 && _services.gui.k2SceneResources) {
        return &_services.gui.k2SceneResources->audioClips;
    }
    return nullptr;
}

ResourceServices &MainMenu::themeSceneResources() const {
    if (_theme == MenuTheme::K2 && _services.gui.k2SceneResources) {
        return *_services.gui.k2SceneResources;
    }
    return _services.resource;
}

void MainMenu::preload(IGUI &gui) {
    GameGUI::preload(gui);
    gui.setResolution(800, 600);
}

void MainMenu::onGUILoaded() {
    // On a wide screen the logos keep their aspect; the stage, the buttons
    // and the module list stretch.
    for (auto tag : {"LBL_GAMELOGO", "LBL_BW", "LBL_LUCAS"}) {
        _gui->setControlKeepsAspect(tag, true);
    }
    _gui->refreshLayout();
    bindControls();

    if (_theme) {
        // K1's theme draws its starfield backdrop behind the stage; K2's
        // stage room is its own backdrop.
        if (!isTSL()) {
            loadBackground(BackgroundType::Menu);
        }
        // K2-only: the music player has no K1 content, so it is hidden, and
        // the buttons below it close the gap.
        if (_controls.BTN_MUSIC) {
            _controls.BTN_MUSIC->setVisible(false);
            int step = _controls.BTN_OPTIONS->extent().top - _controls.BTN_MUSIC->extent().top;
            for (auto &button : {_controls.BTN_OPTIONS, _controls.BTN_EXIT}) {
                auto extent = button->extent();
                extent.top -= step;
                button->setExtent(extent);
            }
        }
    } else if (!_game.isTSL()) {
        loadBackground(BackgroundType::Menu);
    }

    _controls.LB_MODULES->setVisible(false);
    _controls.LBL_NEWCONTENT->setVisible(false);
    _controls.LBL_BW->setVisible(false);
    _controls.LBL_LUCAS->setVisible(false);
    // Co-op (co-op design notes, "Menus") takes the Movies slot, between Load
    // Game and Options: this engine has no movie browser, so the slot was a
    // disabled button.
    _controls.BTN_MOVIES->setTextMessage("Join Co-op");
    const auto *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
    if (isTSL() && language && std::string_view(language) == "ru") {
        auto font = _services.resource.fonts.get("fb_cyrillic");
        if (font) {
            for (const auto &[control, caption] : {
            std::pair {_controls.BTN_NEWGAME, u8"\u041d\u043e\u0432\u0430\u044f \u0438\u0433\u0440\u0430"},
            std::pair {_controls.BTN_LOADGAME, u8"\u0417\u0430\u0433\u0440\u0443\u0437\u0438\u0442\u044c \u0438\u0433\u0440\u0443"},
            std::pair {_controls.BTN_MOVIES, u8"\u0412\u043e\u0439\u0442\u0438 \u0432 \u043a\u043e\u043e\u043f"},
            std::pair {_controls.BTN_OPTIONS, u8"\u041d\u0430\u0441\u0442\u0440\u043e\u0439\u043a\u0438"},
            std::pair {_controls.BTN_MUSIC, u8"\u041c\u0443\u0437\u044b\u043a\u0430"},
            std::pair {_controls.BTN_EXIT, u8"\u0412\u044b\u0445\u043e\u0434"}}) {
                if (control) {
                    control->setTextFont(font);
                    control->setTextMessage(caption);
                }
            }
        }
    }
    _controls.BTN_MOVIES->setDisabled(false);
    _controls.BTN_MOVIES->setOnClick([this]() {
        openCoop();
    });
    _controls.BTN_OPTIONS->setOnClick([this]() {
        openOptions();
    });

    if (_controls.BTN_MOREGAMES) {
        _controls.BTN_MOREGAMES->setVisible(false);
    }
    if (_controls.BTN_TSLRCM) {
        _controls.BTN_TSLRCM->setVisible(false);
    }

    // Hide warp button in developer mode
    if (!_game.options().game.developer) {
        _controls.BTN_WARP->setVisible(false);
    }

    _controls.BTN_NEWGAME->setOnClick([this]() {
        startNewGame(selectedCampaign());
    });
    _controls.BTN_LOADGAME->setOnClick([this]() {
        openLoadGame(selectedCampaign());
    });
    _controls.BTN_EXIT->setOnClick([this]() {
        _game.quit();
    });
    _controls.BTN_WARP->setOnClick([this]() {
        startModuleSelection();
    });
    _controls.LB_MODULES->setOnItemClick([this](const std::string &item) {
        onModuleSelected(item);
    });

    const auto *roleplay = std::getenv("FORCEBOND_ROLEPLAY_MENU");
    if (roleplay && std::string_view(roleplay) == "1") {
        _controls.BTN_NEWGAME->setTextMessage("Force Bond Hard RolePlay");
        _controls.BTN_NEWGAME->setOnClick([this]() {
            _game.showMessageBox("The official Force Bond Hard RolePlay server is not available yet.");
        });
        _controls.BTN_LOADGAME->setTextMessage("Server Browser");
        _controls.BTN_LOADGAME->setOnClick([this]() {
            _game.showMessageBox("No Roleplay servers are available yet.");
        });
        _controls.BTN_MOVIES->setVisible(false);
    } else if (isTSL()) {
        _badgesEnabled = true;
        if (_game.midnightSignalAvailable()) addMidnightSignalButton();
    }

    setup3DView();
    configureButtons();
}

void MainMenu::addMidnightSignalButton() {
    auto shell = _presentationResources.gffs.get(_resRef, resource::ResType::Gui);
    if (!shell || !_controls.BTN_MUSIC) return;
    auto parsed = resource::generated::parseGUI(*shell);
    auto entry = std::find_if(parsed.CONTROLS.begin(), parsed.CONTROLS.end(),
                              [](const auto &control) { return control.TAG == "BTN_MUSIC"; });
    if (entry == parsed.CONTROLS.end()) return;
    auto layout = *entry;
    layout.TAG = "BTN_MIDNIGHT";
    auto control = _gui->newControl(gui::ControlType::Button, layout.TAG);
    if (!control) return;
    control->load(layout);
    _midnightButton = std::shared_ptr<Button>(static_cast<Button *>(control.release()));
    _gui->addControlToBack(_midnightButton, IGUI::ControlCoordinates::Authored);
    const int row = _controls.BTN_MUSIC->extent().top - _controls.BTN_MOVIES->extent().top;
    for (auto *button : {_controls.BTN_MUSIC.get(), _controls.BTN_OPTIONS.get(),
                         _controls.BTN_EXIT.get(), _controls.BTN_WARP.get()}) {
        if (!button) continue;
        auto extent = button->extent();
        extent.top += row;
        button->setExtent(extent);
    }
    const auto *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
    const bool russian = language && std::string_view(language) == "ru";
    if (russian) {
        if (auto font = _services.resource.fonts.get("fb_cyrillic")) _midnightButton->setTextFont(font);
    }
    _midnightButton->setTextMessage(russian ? u8"\u041f\u043e\u043b\u0443\u043d\u043e\u0447\u043d\u044b\u0439 \u0441\u0438\u0433\u043d\u0430\u043b" : "Midnight Signal");
    _midnightButton->setDisabled(false);
    setButtonColors(*_midnightButton);
    _midnightButton->setOnClick([this] { _game.openMidnightSignalMenu(); });
}

void MainMenu::configureButtons() {
    setButtonColors(*_controls.BTN_EXIT);
    setButtonColors(*_controls.BTN_LOADGAME);
    setButtonColors(*_controls.BTN_MOVIES);
    _controls.BTN_MOVIES->setBorderColorOverride({0.18f, 0.72f, 0.64f});
    _controls.BTN_MOVIES->setTextColor({0.52f, 0.91f, 0.84f});
    setButtonColors(*_controls.BTN_NEWGAME);
    setButtonColors(*_controls.BTN_OPTIONS);

    if (_controls.BTN_MUSIC) {
        setButtonColors(*_controls.BTN_MUSIC);
    }
}

Campaign MainMenu::selectedCampaign() const {
    // Campaign selector hook: when the K2 campaign is added, the choice the
    // player makes on the main menu is returned here. K1 is the only one.
    return Campaign::K1;
}

void MainMenu::startNewGame(Campaign campaign) {
    switch (campaign) {
    case Campaign::K1:
    default:
        _game.startCharacterGeneration();
        break;
    }
}

void MainMenu::openLoadGame(Campaign campaign) {
    switch (campaign) {
    case Campaign::K1:
    default:
        _game.openSaveLoad(SaveLoadMode::LoadFromMainMenu);
        break;
    }
}

void MainMenu::setButtonColors(Control &control) {
    control.setTextColor(_baseColor);
    control.setHilightColor(_hilightColor);
}

void MainMenu::setup3DView() {
    if (_theme) {
        buildThemedScene();
        return;
    }
    if (_game.isTSL()) {
        refreshScene();
        return;
    }

    auto &sceneGraph = _services.scene.graphs.get(kSceneMainMenu);
    const Control::Extent &extent = _controls.LBL_3DVIEW->extent();
    float aspect = extent.width / static_cast<float>(extent.height);

    SceneInitializer(sceneGraph)
        .aspect(aspect)
        .depth(kDefaultClipPlaneNear, 10.0f)
        .modelSupplier(bind(&MainMenu::getKotorModel, this, std::placeholders::_1))
        .modelScale(kKotorModelSize)
        .cameraFromModelNode("camerahook")
        .invoke();

    _controls.LBL_3DVIEW->setSceneName(kSceneMainMenu);
}

void MainMenu::refreshScene() {
    // A client can leave a session started through Join Co-op. Restore
    // main menu input instead of leaving the old connection panel on top.
    if (_coopMenu) _coopMenu->close();
    if (_theme) {
        if (_controls.LBL_3DVIEW) {
            buildThemedScene();
        }
        return;
    }
    if (!_game.isTSL() || !_controls.LBL_3DVIEW) return;

    if (_controls.LB_MODULES && _controls.LB_MODULES->isVisible()) {
        _controls.LB_MODULES->setVisible(false);
        for (auto &button : {_controls.BTN_EXIT, _controls.BTN_LOADGAME,
                 _controls.BTN_MOVIES, _controls.BTN_NEWGAME, _controls.BTN_OPTIONS,
                 _controls.BTN_MUSIC}) {
            button->setVisible(true);
        }
        const auto *roleplay = std::getenv("FORCEBOND_ROLEPLAY_MENU");
        if (roleplay && std::string_view(roleplay) == "1") _controls.BTN_MOVIES->setVisible(false);
        _controls.BTN_WARP->setVisible(_game.options().game.developer);
        if (_midnightButton) _midnightButton->setVisible(true);
        _controls.LBL_GAMELOGO->setVisible(true);
    }
    _controls.LBL_3DVIEW->setVisible(true);

    // clear() drops roots but keeps the node arena. Replace only this scene so
    // repeated returns also release obsolete emitters, cameras and listeners.
    _leader.reset();
    _services.scene.graphs.reset(kSceneMainMenu);
    auto &sceneGraph = _services.scene.graphs.get(kSceneMainMenu);
    const auto &state = _game.options().game.menuPresentation;
    const auto &extent = _controls.LBL_3DVIEW->extent();
    auto model = _services.resource.models.get(state.modelResRef(true));
    if (!model) return;
    auto environment = sceneGraph.newModel(*model, ModelUsage::GUI);
    if (!environment) return;
    SceneInitializer(sceneGraph)
        .aspect(extent.width / static_cast<float>(extent.height))
        .depth(0.1f, 10000.0f)
        .perspective(glm::radians(22.7259998f))
        .modelScale(1.0f)
        .prewarmEmitters()
        .modelSupplier([environment](ISceneGraph &) { return environment; })
        .invoke();
    if (auto room = _services.resource.models.get("gui3d_room")) {
        sceneGraph.clear();
        sceneGraph.addRoot(sceneGraph.newModel(*room, ModelUsage::Room));
        sceneGraph.addRoot(environment);
    }
    // mainmenu03 also has a character-local camerahook. Select the scene's
    // direct child by number, avoiding the duplicate-name lookup entirely.
    if (auto camera = sceneGraph.camera()) {
        for (const auto &child : model->rootNode()->children()) {
            if (child->name() == "camerahook") {
                environment->getNodeByNumber(child->number())->addChild(camera->get());
                break;
            }
        }
    }
    environment->playAnimation("default", nullptr, AnimationProperties::fromFlags(AnimationFlags::loop));
    _controls.LBL_3DVIEW->setSceneName(kSceneMainMenu);

    if (MenuPresentation::validateSelector(state.selector) == 4 && state.leader) {
        try {
            _leader = _game.newPresentationCreature(kSceneMainMenu);
            _leader->setPresentation(*state.leader);
            auto placement = environment->getNodeByName("cutscenedummy");
            _leader->setPosition(placement ? glm::vec3(placement->absoluteTransform()[3]) : glm::vec3(0.0f, -1.0f, 0.0f));
            // The authored menu actor faces -Y, toward the camera.
            _leader->setFacing(glm::pi<float>());
            _leader->loadAppearance();
            auto node = std::static_pointer_cast<ModelSceneNode>(_leader->sceneNode());
            if (node) {
                // Resolve through the supermodel and propagate to the head,
                // without any runtime action or AI state.
                auto animation = node->model().getAnimation("evil") ? "evil" : "pause1";
                if (std::string_view(animation) != "evil") {
                    warn("Main menu leader model has no evil animation");
                }
                node->playAnimation(animation, nullptr,
                    AnimationProperties::fromFlags(AnimationFlags::loop | AnimationFlags::propagate));
                sceneGraph.addRoot(node);
            } else {
                _leader.reset();
            }
        } catch (const std::exception &ex) {
            _leader.reset();
            warn(std::string("Could not build main menu leader: ") + ex.what());
        }
    }
}

std::shared_ptr<ModelSceneNode> MainMenu::getKotorModel(ISceneGraph &sceneGraph) {
    auto model = _services.resource.models.get("mainmenu");
    if (!model) {
        return nullptr;
    }
    return sceneGraph.newModel(*model, ModelUsage::GUI);
}

void MainMenu::openOptions() {
    _optionsPanels.open(guiResRef("optionsmain"));
}

PresentationGUI *MainMenu::inputPage() {
    if (_coopMenu && _coopMenu->isOpen()) {
        return _coopMenu->inputPage();
    }
    return this;
}

void MainMenu::openCoop() {
    if (!_coopMenu) {
        auto menu = std::make_unique<CoopMenu>(_game, _services, CoopMenu::Place::MainMenu);
        try {
            menu->init();
        } catch (const std::exception &e) {
            warn(std::string("Co-op screen did not load: ") + e.what());
            return;
        }
        menu->setHostActions([this]() { startNewGame(selectedCampaign()); },
                             [this]() { openLoadGame(selectedCampaign()); });
        _coopMenu = std::move(menu);
    }
    _coopMenu->open();
}

bool MainMenu::handle(const input::Event &event) {
    // Any input holds off the idle theme rotation.
    _themeFade.resetIdle();
    if (_optionsPanels.isOpen()) {
        _optionsPanels.handle(event);
        return true;
    }
    if (_coopMenu && _coopMenu->isOpen()) {
        return _coopMenu->handle(event);
    }
    if (_badgesEnabled && !_controls.LB_MODULES->isVisible() && _badges.handle(_game, event)) return true;
    return GameGUI::handle(event);
}

void MainMenu::update(float dt) {
    if (_theme) {
        bool idleMenu = !_badges.open() && !_optionsPanels.isOpen() && !(_coopMenu && _coopMenu->isOpen()) &&
                        !(_controls.LB_MODULES && _controls.LB_MODULES->isVisible());
        bool rotate = idleMenu && _game.menuThemeMode() == MenuThemeMode::Rotate;
        if (_themeFade.update(dt, rotate)) {
            _themeSwitchRequested = true;
        }
    }
    if (_optionsPanels.isOpen()) {
        _optionsPanels.update(dt);
        return;
    }
    if (_coopMenu && _coopMenu->isOpen()) {
        _coopMenu->update(dt);
        return;
    }
    GameGUI::update(dt);
}

void MainMenu::render() {
    if (_optionsPanels.isOpen()) {
        _optionsPanels.render();
        return;
    }
    if (_coopMenu && _coopMenu->isOpen()) {
        _coopMenu->render();
        return;
    }
    GameGUI::render();
    if (_badgesEnabled && !_controls.LB_MODULES->isVisible()) _badges.render(_game, _services);
    renderThemeFade();
}

void MainMenu::startModuleSelection() {
    loadModuleNames();

    _controls.LB_MODULES->setVisible(true);
    _controls.BTN_EXIT->setVisible(false);
    _controls.BTN_LOADGAME->setVisible(false);
    _controls.BTN_MOVIES->setVisible(false);
    _controls.BTN_NEWGAME->setVisible(false);
    _controls.BTN_OPTIONS->setVisible(false);
    _controls.BTN_WARP->setVisible(false);
    if (_midnightButton) _midnightButton->setVisible(false);
    _controls.LBL_3DVIEW->setVisible(false);
    _controls.LBL_GAMELOGO->setVisible(false);

    if (_controls.BTN_MUSIC) {
        _controls.BTN_MUSIC->setVisible(false);
    }
    if (_controls.LBL_MENUBG) {
        _controls.LBL_MENUBG->setVisible(false);
    }
}

void MainMenu::loadModuleNames() {
    for (auto &module : _game.moduleNames()) {
        ListBox::Item item;
        item.tag = module;
        item.text = module;
        _controls.LB_MODULES->addItem(std::move(item));
    }
}

void MainMenu::onModuleSelected(const std::string &name) {
    _game.loadModule(name);
}

namespace {

// Idle loops tried in order; creature supermodels carry the first.
constexpr std::array<const char *, 3> kLineupAnimations {{"pause1", "pause2", "default"}};

std::vector<MenuLineupEntry> loadMenuLineup(const std::filesystem::path &settingsPath) {
    if (!settingsPath.empty()) {
        auto path = settingsPath.parent_path() / kMenuLineupFilename;
        std::ifstream input(path);
        if (input) {
            auto parsed = parseMenuLineup(input);
            if (!parsed.empty()) {
                return parsed;
            }
            warn("Main menu lineup file has no valid rows, using the default: " + path.string());
        }
    }
    return defaultMenuLineup();
}

/** Scopes the textures of nodes created on a stage to one game's resources. */
class NodeResourcesScope {
public:
    NodeResourcesScope(ISceneGraph &sceneGraph, ResourceServices *resources) :
        _sceneGraph(sceneGraph) {
        _sceneGraph.setNodeResources(resources);
    }
    ~NodeResourcesScope() { _sceneGraph.setNodeResources(nullptr); }

private:
    ISceneGraph &_sceneGraph;
};

} // namespace

void MainMenu::buildThemedScene() {
    _leader.reset();
    _lineupNames.clear();
    _services.scene.graphs.reset(kSceneMainMenu);
    auto &sceneGraph = _services.scene.graphs.get(kSceneMainMenu);

    // The stage: K2's is its empty menu stage, K1's the menu stage with its
    // own character hidden. Both carry the camera hook and placement dummy.
    auto &stageResources = themeSceneResources();
    bool k2Stage = &stageResources != &_services.resource;
    NodeResourcesScope stageScope(sceneGraph, k2Stage ? &stageResources : nullptr);
    auto model = stageResources.models.get(k2Stage ? "mainmenu05" : "mainmenu");
    if (!model) {
        return;
    }
    auto environment = sceneGraph.newModel(*model, ModelUsage::GUI);
    if (!environment) {
        return;
    }
    const auto &extent = _controls.LBL_3DVIEW->extent();
    SceneInitializer(sceneGraph)
        .aspect(extent.width / static_cast<float>(extent.height))
        .depth(0.1f, 10000.0f)
        .perspective(glm::radians(22.7259998f))
        .modelScale(1.0f)
        .prewarmEmitters()
        .modelSupplier([environment](ISceneGraph &) { return environment; })
        .invoke();
    if (k2Stage) {
        if (auto room = stageResources.models.get("gui3d_room")) {
            sceneGraph.clear();
            sceneGraph.addRoot(sceneGraph.newModel(*room, ModelUsage::Room));
            sceneGraph.addRoot(environment);
        }
    }
    if (auto camera = sceneGraph.camera()) {
        for (const auto &child : model->rootNode()->children()) {
            if (child->name() == "camerahook") {
                environment->getNodeByNumber(child->number())->addChild(camera->get());
                break;
            }
        }
    }
    environment->playAnimation("default", nullptr, AnimationProperties::fromFlags(AnimationFlags::loop));

    glm::vec3 placement(0.0f, -1.0f, 0.0f);
    if (auto dummy = environment->getNodeByName("cutscenedummy")) {
        placement = glm::vec3(dummy->absoluteTransform()[3]);
        // The stage's own character hangs under the dummy...
        dummy->setEnabled(false);
    }
    // ...and its skinned meshes under the character's hook. Skinned meshes
    // are not children of the hook in the scene tree, so every node of the
    // hook's model subtree is disabled by name.
    std::function<void(const ModelNode &)> hideSubtree = [&](const ModelNode &node) {
        if (auto sceneNode = environment->getNodeByName(node.name())) {
            sceneNode->setEnabled(false);
        }
        for (const auto &child : node.children()) {
            hideSubtree(*child);
        }
    };
    for (const auto &child : model->rootNode()->children()) {
        auto name = boost::to_lower_copy(child->name());
        if (name != "camerahook" && boost::ends_with(name, "hook")) {
            hideSubtree(*child);
        }
    }
    sceneGraph.setNodeResources(nullptr);
    addLineup(sceneGraph, glm::translate(glm::mat4(1.0f), placement));
    _controls.LBL_3DVIEW->setSceneName(kSceneMainMenu);
}

void MainMenu::addLineup(ISceneGraph &sceneGraph, const glm::mat4 &placement) {
    // One character at a time, on the stage's own spot, rotating through the
    // lineup: overlapping several in a one-character scene reads as a mix-up.
    auto entries = loadMenuLineup(_game.userSettings().path());
    auto *k2Resources = _services.gui.k2SceneResources;
    auto last = _game.userSettings().get(kMenuLastCharacterKey);
    auto next = nextMenuCharacter(entries, k2Resources != nullptr, last.value_or(""));
    if (!next) {
        return;
    }
    const auto &entry = entries[*next];
    _game.userSettings().set(kMenuLastCharacterKey, entry.name);
    _game.userSettings().save();
    auto &resources = entry.source == MenuTheme::K2 ? *k2Resources : _services.resource;
    std::shared_ptr<ModelSceneNode> character;
    {
        NodeResourcesScope scope(sceneGraph, entry.source == MenuTheme::K2 ? k2Resources : nullptr);
        try {
            character = buildLineupCharacter(sceneGraph, resources, entry.appearance);
        } catch (const std::exception &ex) {
            warn("Main menu lineup: " + entry.name + ": " + ex.what());
        }
    }
    if (!character) {
        warn("Main menu lineup: no model for " + entry.name);
        return;
    }
    // Menu actors face -Y, toward the camera.
    character->setLocalTransform(glm::rotate(placement, glm::pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f)));
    sceneGraph.addRoot(character);
    _lineupNames.push_back(entry.name);
}

std::shared_ptr<ModelSceneNode> MainMenu::buildLineupCharacter(ISceneGraph &sceneGraph,
                                                               ResourceServices &resources,
                                                               const std::string &appearanceLabel) {
    auto appearance = resources.twoDas.get("appearance");
    if (!appearance) {
        return nullptr;
    }
    int row = appearance->indexByCellValue("label", appearanceLabel);
    if (row < 0) {
        return nullptr;
    }
    // Character models (type B) wear their body B, the character's own
    // clothes; full models carry everything in the race column.
    bool character = boost::iequals(appearance->getString(row, "modeltype"), "B");
    std::string bodyName = boost::to_lower_copy(appearance->getString(row, character ? "modelb" : "race"));
    if (bodyName.empty()) {
        bodyName = boost::to_lower_copy(appearance->getString(row, "race"));
    }
    auto bodyModel = bodyName.empty() ? nullptr : resources.models.get(bodyName);
    if (!bodyModel) {
        return nullptr;
    }
    auto body = sceneGraph.newModel(*bodyModel, ModelUsage::Creature);
    if (!body) {
        return nullptr;
    }
    std::string texName = boost::to_lower_copy(appearance->getString(row, character ? "texb" : "racetex"));
    if (!texName.empty()) {
        auto texture = resources.textures.get(character ? texName + "01" : texName, TextureUsage::MainTex);
        if (!texture && character) {
            texture = resources.textures.get(texName, TextureUsage::MainTex);
        }
        if (texture) {
            body->setMainTexture(texture.get());
        }
    }
    if (character) {
        int headRow = appearance->getInt(row, "normalhead", -1);
        auto heads = headRow >= 0 ? resources.twoDas.get("heads") : nullptr;
        std::string headName = heads ? boost::to_lower_copy(heads->getString(headRow, "head")) : "";
        if (auto headModel = headName.empty() ? nullptr : resources.models.get(headName)) {
            auto head = sceneGraph.newModel(*headModel, ModelUsage::Creature);
            body->attach("headhook", *head);
        }
    }
    for (const char *animation : kLineupAnimations) {
        if (body->model().getAnimation(animation)) {
            body->playAnimation(animation, nullptr,
                                AnimationProperties::fromFlags(AnimationFlags::loop | AnimationFlags::propagate));
            break;
        }
    }
    return body;
}

// Keep both the hit box and the artwork on the bottom bar, outside LB_DESC.
static glm::vec3 badgeButton(const PresentationGUI &page) {
    auto close = page.controlByTag("BTN_EXIT");
    if (!close || !close->isVisible()) return glm::vec3(0.f);
    auto offset = page.guiControlOffset();
    const auto &r = close->extent();
    return {float(offset.x + r.left + r.width) + r.height*.45f,
            float(offset.y + r.top), float(r.height)};
}

bool BadgePanel::handle(Game &_game, const input::Event &e, const PresentationGUI *inMenu) {
    const auto &opt = _game.options().graphics;
    float s = std::min(opt.width / 960.f, opt.height / 540.f);
    auto hit = [&](float x, float y) {
        if (_badgesOpen) {
            x -= opt.width * .5f;
            y -= opt.height * .5f;
            return x >= 310*s && x <= 435*s && y >= -247*s && y <= -192*s;
        }
        if (inMenu) {
            const auto b = badgeButton(*inMenu);
            return b.z > 0 && x >= b.x && x < b.x+b.z && y >= b.y && y < b.y+b.z;
        }
        return x >= 18*s && x <= 72*s && y >= opt.height-72*s && y <= opt.height-18*s;
    };
    auto tabAt = [&](float x, float y) {
        x = (x - opt.width * .5f) / s + 432;
        y = (y - opt.height * .5f) / s + 245;
        if (y < 53 || y > 89) return -1;
        if (x >= 18 && x <= 427) return 0;
        if (x >= 437 && x <= 846) return 1;
        return -1;
    };
    if (e.type == input::EventType::MouseMotion) {
        _badgesHover = hit(e.motion.x, e.motion.y);
        _badgeTabHover = _badgesOpen ? tabAt(e.motion.x, e.motion.y) : -1;
    }
    if (_badgesOpen && e.type == input::EventType::MouseButtonUp && e.button.button == input::MouseButton::Left) {
        if (!_eventBadges) {
            float x = (e.button.x - opt.width*.5f)/s;
            float y = (e.button.y - opt.height*.5f)/s;
            if (y >= 205 && y <= 242 && std::abs(x) <= 165) {
                _page = x < 0 ? 0 : 1;
                return true;
            }
        }
        int page = tabAt(e.button.x,e.button.y);
        if (page >= 0) {
            _eventBadges = page == 1;
            _page = 0;
            return true;
        }
    }
    bool toggle = !inMenu && e.type == input::EventType::KeyDown && !e.key.repeat && e.key.code == input::KeyCode::F8;
    if (_badgesOpen && e.type == input::EventType::KeyDown && e.key.code == input::KeyCode::Escape) toggle = true;
    if (e.type == input::EventType::MouseButtonDown && hit(e.button.x,e.button.y)) return true;
    if (e.type == input::EventType::MouseButtonUp && e.button.button == input::MouseButton::Left && hit(e.button.x,e.button.y)) toggle = true;
    if (toggle) {
        _badgesOpen = !_badgesOpen;
        _badgesHover = false;
        _badgeTabHover = -1;
        if (_badgesOpen) {
            _eventBadges = false;
            _page = 0;
            _badgesEarned = badges::read();
        }
        info(_badgesOpen ? "Achievements opened: " + std::to_string(_badgesEarned.size()) : "Achievements closed");
        return true;
    }
    return _badgesOpen;
}

void BadgePanel::render(Game &_game, ServicesView &_services, const PresentationGUI *inMenu, bool toast) {
    auto &g = _services.graphics;
    const auto &opt = _game.options().graphics;
    auto font = _services.resource.fonts.get("fb_cyrillic");
    if (!font) font = _services.resource.fonts.get("fnt_d16x16");
    if (!font) return;
    const auto *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
    bool ru = language && std::string_view(language) == "ru";
    float s = std::min(opt.width / 960.f, opt.height / 540.f);
    float w = opt.width / s, h = opt.height / s;
    const glm::vec3 gold(.99f,.82f,.47f), teal(.25f,.9f,.79f), muted(.58f,.72f,.73f);
    g.uniforms.setGlobals([&](auto &v) {
        v.reset();
        v.projection = glm::ortho(0.f,float(opt.width),float(opt.height),0.f,0.f,100.f);
        v.projectionInv = glm::inverse(v.projection);
    });
    auto rect = [&](float x,float y,float a,float b,glm::vec3 c,float alpha=1.f) {
        g.uniforms.setLocals([&](auto &v) {
            v.reset();
            v.model = glm::scale(glm::translate(glm::mat4(1), glm::vec3(x*s,y*s,0)),glm::vec3(a*s,b*s,1));
            v.color = glm::vec4(c,alpha);
        });
        g.context.useProgram(g.shaderRegistry.get(ShaderProgramId::mvpColor));
        g.meshRegistry.get(MeshName::quad).draw(g.statistic);
    };
    auto text = [&](float x,float y,float size,float maxWidth,const std::string &str,glm::vec3 color) {
        float scale = std::min(size / float(font->height()), maxWidth / std::max(1.f,font->measure(str)));
        font->render(str,glm::vec3(x*s,y*s,0),color,TextGravity::RightCenter,scale*s);
    };
    auto pixelIcon = [&](float x,float y,float z,glm::vec3 color,const char *const *rows,int count) {
        // Snap shared edges once to physical pixels, including fractional HUD scales.
        float unit=std::max(1.f,std::round(2*z*s))/s;
        x=std::round(x*s)/s; y=std::round(y*s)/s;
        for(int j=0;j<count;++j) {
            for(int i=0;rows[j][i];) {
                if(rows[j][i]!='#'){++i;continue;}
                int start=i;
                while(rows[j][i]=='#')++i;
                rect(x+start*unit,y+j*unit,(i-start)*unit,unit,color);
            }
        }
    };
    auto cup = [&](float x,float y,float z,glm::vec3 c) {
        static constexpr const char *rows[]={
            "..#########..","#############","#..#######..#","#..#######..#",
            ".###########.","....#####....",".....###.....","......#......",
            "......#......","....#####....","...#######..."};
        pixelIcon(x,y,z,c,rows,11);
    };
    auto mystery = [&](float x,float y,glm::vec3 c) {
        static constexpr const char *rows[]={
            ".#####.","#######","##...##",".....##","....###","..####.",
            "..##...",".......","..##..."};
        pixelIcon(x,y,1.5f,c,rows,9);
    };
    g.context.withDepthTestMode(DepthTestMode::None,[&] {
        g.context.withBlendMode(BlendMode::Normal,[&] {
            if (toast) {
                const auto &entry = *badges::pending.front();
                float t = badges::elapsed;
                float k = std::clamp(std::min(t/.38f, (badges::duration-t)/.32f), 0.f, 1.f);
                float left = w - 309 + 313*(1-k*k*(3-2*k)), top = 61;
                rect(left,top,293,59,{.012f,.056f,.062f},.96f);
                rect(left,top,2,59,gold);
                rect(left+2,top+57,291*(1-t/badges::duration),2,teal);
                cup(left+13,top+14,1.22f,gold);
                text(left+56,top+17,14,226,ru?u8"Новое достижение":"Achievement unlocked",teal);
                text(left+56,top+37,19,226,ru?entry.ru:entry.title,gold);
                return;
            }
            if (!_badgesOpen && inMenu) {
                const auto b = badgeButton(*inMenu) / s;
                if (b.z <= 2) return;
                rect(b.x,b.y,b.z,b.z,_badgesHover?gold:teal);
                rect(b.x+1,b.y+1,b.z-2,b.z-2,_badgesHover?glm::vec3(.07f,.27f,.24f):glm::vec3(.02f,.08f,.09f));
                cup(b.x+b.z*.15f,b.y+b.z*.17f,b.z/37.f,gold);
                if (_badgesHover)
                    text(b.x+b.z+9,b.y+b.z*.5f,15,144,ru?u8"Достижения":"Achievements",gold);
                return;
            }
            if (!_badgesOpen) {
                rect(18,h-72,54,54,_badgesHover?gold:teal);
                rect(19,h-71,52,52,_badgesHover?glm::vec3(.07f,.27f,.24f):glm::vec3(.02f,.08f,.09f));
                cup(29,h-60,1.26f,gold);
                if (_badgesHover) text(83,h-45,17,210,ru?u8"\u0414\u043e\u0441\u0442\u0438\u0436\u0435\u043d\u0438\u044f  [F8]":"Achievements  [F8]",gold);
                return;
            }
            const float x=w*.5f-432, y=h*.5f-245;
            rect(0,0,w,h,{0,.017f,.02f},.91f);
            rect(x,y,864,490,{.09f,.41f,.37f});
            rect(x+1,y+1,862,488,{.012f,.056f,.062f});
            cup(x+21,y+15,1.35f,gold);
            text(x+69,y+30,29,400,ru?u8"\u0414\u041e\u0421\u0422\u0418\u0416\u0415\u041d\u0418\u042f":"ACHIEVEMENTS",gold);
            text(x+573,y+30,18,140,std::to_string(_badgesEarned.size())+" / "+std::to_string(std::size(badges::catalogue)),teal);
            text(x+753,y+30,16,104,ru?u8"\u0417\u0430\u043a\u0440\u044b\u0442\u044c  [Esc]":"Close  [Esc]",_badgesHover?gold:teal);
            int total[2]{}, earnedCount[2]{};
            for (const auto &entry : badges::catalogue) {
                ++total[entry.event];
                if (_badgesEarned.count(entry.id)) ++earnedCount[entry.event];
            }
            for (int page=0; page<2; ++page) {
                const bool active = page == int(_eventBadges);
                const auto color = active ? gold : (_badgeTabHover==page ? teal : muted);
                const float left = x+18+419*page;
                rect(left,y+53,409,36,active ? glm::vec3(.055f,.215f,.193f) : glm::vec3(.024f,.11f,.115f));
                const char *label = page ? (ru?u8"\u0421\u041e\u0411\u042b\u0422\u0418\u042f":"EVENTS") : (ru?u8"\u041a\u0410\u041c\u041f\u0410\u041d\u0418\u042f":"CAMPAIGN");
                text(left+15,y+70,19,250,label,color);
                text(left+324,y+70,16,80,std::to_string(earnedCount[page])+" / "+std::to_string(total[page]),color);
                rect(left,y+87,409,2,active ? teal : glm::vec3(.09f,.23f,.22f));
            }
            if (!_eventBadges) {
                for (int p=0; p<2; ++p) {
                    const float l=x+269+p*165;
                    const bool active=p==_page;
                    rect(l,y+452,161,29,active?glm::vec3(.055f,.215f,.193f):glm::vec3(.024f,.11f,.115f));
                    text(l+14,y+466,16,135,p ? (ru?u8"Путешествие":"Journey") : (ru?u8"Испытания":"Challenges"),active?gold:teal);
                }
            }
            int i=0, index=0;
            for (const auto &a:badges::catalogue) {
                if (a.event != _eventBadges) continue;
                if (index++ / 12 != _page) continue;
                const bool earned = _badgesEarned.count(a.id)>0;
                const bool hidden = !earned && a.secret;
                float l=x+18+419*(i%2), t=y+96+59*(i/2);
                auto accent=earned?gold:(hidden?glm::vec3(.65f,.56f,.8f):muted);
                rect(l,t,409,56,earned?glm::vec3(.055f,.17f,.155f):glm::vec3(.03f,.105f,.115f));
                rect(l,t,2,56,accent);
                if (earned) cup(l+15,t+19,1,accent);
                else if (hidden) mystery(l+17,t+16,accent);
                else {
                    rect(l+19,t+18,16,16,muted); rect(l+22,t+21,10,12,{.03f,.105f,.115f});
                    rect(l+16,t+27,22,15,muted); rect(l+25,t+31,4,7,{.03f,.105f,.115f});
                }
                text(l+55,t+17,18,342,hidden?(ru?u8"\u0421\u0435\u043a\u0440\u0435\u0442\u043d\u043e\u0435 \u0434\u043e\u0441\u0442\u0438\u0436\u0435\u043d\u0438\u0435":"Secret achievement"):(ru?a.ru:a.title),earned?gold:accent);
                text(l+55,t+39,15,342,hidden?(ru?u8"\u0423\u0441\u043b\u043e\u0432\u0438\u0435 \u0441\u043a\u0440\u044b\u0442\u043e":"Condition hidden"):(ru?a.goalRu:a.goal),earned?teal:muted);
                ++i;
            }
        });
    });
}

void MainMenu::renderThemeFade() {
    float alpha = _themeFade.alpha();
    if (alpha <= 0.0f) {
        return;
    }
    auto &graphics = _services.graphics;
    const auto &options = _game.options().graphics;
    graphics.uniforms.setGlobals([&](auto &globals) {
        globals.reset();
        globals.projection = glm::ortho(0.0f, static_cast<float>(options.width),
                                        static_cast<float>(options.height), 0.0f, 0.0f, 100.0f);
        globals.projectionInv = glm::inverse(globals.projection);
    });
    graphics.context.withDepthTestMode(DepthTestMode::None, [&]() {
        graphics.context.withBlendMode(BlendMode::Normal, [&]() {
            graphics.uniforms.setLocals([&](auto &locals) {
                locals.reset();
                locals.model = glm::scale(glm::mat4(1.0f), glm::vec3(options.width, options.height, 1.0f));
                locals.color = glm::vec4(0.0f, 0.0f, 0.0f, alpha);
            });
            graphics.context.useProgram(graphics.shaderRegistry.get(ShaderProgramId::mvpColor));
            graphics.meshRegistry.get(MeshName::quad).draw(graphics.statistic);
        });
    });
}

} // namespace game

} // namespace reone
