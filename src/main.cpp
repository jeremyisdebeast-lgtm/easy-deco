#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <cmath>
#include <map>
#include <sstream>
#include <string>
#include <set>
#include <utility>
#include <vector>

using namespace geode::prelude;

// Everything this mod adds goes in this group, so Clear can find it again.
constexpr int DECO_GROUP = 9999;

// One decoration object, stored relative to the block it belongs to.
struct Piece {
    float dx, dy;
    std::string data; // the game's own save string: "key,value,key,value..."
};

// Which sides of a block are open (1 up, 2 right, 4 down, 8 left) -> its decoration.
using Style = std::map<int, std::vector<Piece>>;
using Cell = std::pair<int, int>;
using Props = std::vector<std::pair<std::string, std::string>>;

static Props parse(std::string const& data) {
    Props props;
    std::stringstream in(data);
    std::string key, value;
    while (std::getline(in, key, ',') && std::getline(in, value, ',')) {
        props.emplace_back(key, value);
    }
    return props;
}

static float read(Props const& props, std::string const& key) {
    for (auto const& [k, v] : props) {
        if (k == key) return utils::numFromString<float>(v).unwrapOr(0.f);
    }
    return 0.f;
}

static void write(Props& props, std::string const& key, float value) {
    for (auto& [k, v] : props) {
        if (k == key) {
            v = fmt::format("{}", value);
            return;
        }
    }
    props.emplace_back(key, fmt::format("{}", value));
}

static Cell cell(CCPoint p) {
    return { static_cast<int>(std::lround(p.x)), static_cast<int>(std::lround(p.y)) };
}

static int openSides(std::set<Cell> const& solid, CCPoint p) {
    int mask = 0;
    if (!solid.contains(cell(ccp(p.x, p.y + 30)))) mask |= 1;
    if (!solid.contains(cell(ccp(p.x + 30, p.y)))) mask |= 2;
    if (!solid.contains(cell(ccp(p.x, p.y - 30)))) mask |= 4;
    if (!solid.contains(cell(ccp(p.x - 30, p.y)))) mask |= 8;
    return mask;
}

// Turn a mask clockwise by a number of quarter turns.
static int turn(int mask, int quarters) {
    return ((mask << quarters) | (mask >> (4 - quarters))) & 15;
}

struct $modify(DecoEditorUI, EditorUI) {
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        this->addChild(menu, 100);

        auto size = CCDirector::get()->getWinSize();
        auto learn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Learn"), this, menu_selector(DecoEditorUI::onLearn));
        learn->setPosition({35.f, size.height / 2 + 60.f});
        learn->setScale(.6f);
        learn->m_baseScale = .6f;
        menu->addChild(learn);

        auto deco = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Deco"), this, menu_selector(DecoEditorUI::onDeco));
        deco->setPosition({35.f, size.height / 2 + 25.f});
        deco->setScale(.7f);
        deco->m_baseScale = .7f;
        menu->addChild(deco);

        auto theme = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Theme"), this, menu_selector(DecoEditorUI::onTheme));
        theme->setPosition({35.f, size.height / 2 - 45.f});
        theme->setScale(.6f);
        theme->m_baseScale = .6f;
        menu->addChild(theme);

        auto clear = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Clear"), this, menu_selector(DecoEditorUI::onClear));
        clear->setPosition({35.f, size.height / 2 - 10.f});
        clear->setScale(.6f);
        clear->m_baseScale = .6f;
        menu->addChild(clear);

        return true;
    }

    void clearDeco() {
        std::vector<GameObject*> old;
        for (auto obj : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (obj->belongsToGroup(DECO_GROUP)) old.push_back(obj);
        }
        this->deselectAll();
        for (auto obj : old) this->deleteObject(obj, true);
    }

    std::set<Cell> solidCells() {
        std::set<Cell> solid;
        for (auto obj : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (obj->m_objectType == GameObjectType::Solid) solid.insert(cell(obj->getPosition()));
        }
        return solid;
    }

    std::vector<GameObject*> selection() {
        std::vector<GameObject*> result;
        if (auto many = this->getSelectedObjects(); many && many->count() > 0) {
            for (auto obj : CCArrayExt<GameObject*>(many)) result.push_back(obj);
        } else if (m_selectedObject) {
            result.push_back(m_selectedObject);
        }
        return result;
    }

    static void message(std::string const& text) {
        FLAlertLayer::create("Easy Deco", text, "OK")->show();
    }

    void onClear(CCObject*) {
        this->clearDeco();
    }

    void onLearn(CCObject*) {
        std::vector<GameObject*> blocks, deco;
        std::set<Cell> used;
        for (auto obj : this->selection()) {
            if (obj->m_objectType == GameObjectType::Solid && used.insert(cell(obj->getPosition())).second) {
                blocks.push_back(obj);
            } else if (obj->m_objectType == GameObjectType::Solid || obj->m_objectType == GameObjectType::Decoration) {
                deco.push_back(obj);
            }
        }
        if (blocks.empty() || deco.empty()) {
            return message("Select your decorated blocks AND their decoration, then press Learn.");
        }

        // Each decoration object belongs to the closest selected block.
        std::vector<std::vector<Piece>> pieces(blocks.size());
        for (auto obj : deco) {
            size_t best = 0;
            float bestDistance = 1e9f;
            for (size_t i = 0; i < blocks.size(); i++) {
                auto d = ccpSub(obj->getPosition(), blocks[i]->getPosition());
                float distance = d.x * d.x + d.y * d.y;
                if (distance < bestDistance) {
                    best = i;
                    bestDistance = distance;
                }
            }
            if (bestDistance > 45.f * 45.f) continue;

            auto block = parse(std::string(blocks[best]->getSaveString(m_editorLayer)));
            std::string data(obj->getSaveString(m_editorLayer));
            auto props = parse(data);
            pieces[best].push_back({
                read(props, "2") - read(block, "2"),
                read(props, "3") - read(block, "3"),
                data
            });
        }

        auto solid = this->solidCells();
        Style style;
        for (size_t i = 0; i < blocks.size(); i++) {
            int mask = openSides(solid, blocks[i]->getPosition());
            if (pieces[i].size() > style[mask].size()) style[mask] = pieces[i];
        }

        std::string saved;
        int shapes = 0;
        for (auto const& [mask, list] : style) {
            if (list.empty()) continue;
            shapes++;
            for (auto const& p : list) {
                saved += fmt::format("{}|{}|{}|{}\n", mask, p.dx, p.dy, p.data);
            }
        }
        if (shapes == 0) return message("No decoration was close enough to the blocks.");
        Mod::get()->setSavedValue<std::string>("style", saved);
        message(fmt::format("Learned {} block shapes. Now select other blocks and press Deco.", shapes));
    }

    static Style loadStyle() {
        Style style;
        std::stringstream in(Mod::get()->getSavedValue<std::string>("style"));
        std::string line;
        while (std::getline(in, line)) {
            std::stringstream parts(line);
            std::string mask, dx, dy, data;
            std::getline(parts, mask, '|');
            std::getline(parts, dx, '|');
            std::getline(parts, dy, '|');
            std::getline(parts, data);
            style[utils::numFromString<int>(mask).unwrapOr(0)].push_back({
                utils::numFromString<float>(dx).unwrapOr(0.f),
                utils::numFromString<float>(dy).unwrapOr(0.f),
                data
            });
        }
        return style;
    }

    struct Fields {
        int theme = 0;
    };

    void paint(int channel, ccColor3B color) {
        auto action = m_editorLayer->m_levelSettings->m_effectManager->getColorAction(channel);
        if (!action) return;
        action->m_color = color;
        action->m_fromColor = color;
        action->m_toColor = color;
    }

    // Each press switches to the next color theme.
    void onTheme(CCObject*) {
        struct Theme {
            char const* name;
            ccColor3B background, ground, glow;
        };
        static Theme const themes[] = {
            { "Hell",   { 45, 0, 0 },    { 90, 10, 0 },  { 255, 90, 0 } },
            { "Ice",    { 20, 55, 90 },  { 30, 80, 120 }, { 160, 235, 255 } },
            { "Neon",   { 10, 0, 30 },   { 25, 0, 55 },  { 255, 0, 230 } },
            { "Toxic",  { 5, 30, 5 },    { 10, 55, 10 }, { 130, 255, 0 } },
            { "Night",  { 5, 5, 20 },    { 15, 15, 45 }, { 110, 140, 255 } },
            { "Sunset", { 90, 30, 55 },  { 60, 15, 45 }, { 255, 185, 70 } },
        };
        auto const& theme = themes[m_fields->theme];
        m_fields->theme = (m_fields->theme + 1) % 6;

        this->paint(1000, theme.background);
        this->paint(1001, theme.ground);
        this->paint(1009, theme.ground);
        this->paint(1002, theme.glow); // ground line
        this->paint(1004, theme.glow); // object color

        // Also tint the custom color channels that the added decoration uses.
        for (auto obj : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (!obj->belongsToGroup(DECO_GROUP)) continue;
            for (auto part : { obj->m_baseColor, obj->m_detailColor }) {
                if (part && part->m_colorID > 0 && part->m_colorID < 1000) {
                    this->paint(part->m_colorID, theme.glow);
                }
            }
        }
        m_editorLayer->levelSettingsUpdated();

        Notification::create(fmt::format("{} theme", theme.name))->show();
    }

    void onDeco(CCObject*) {
        auto style = loadStyle();
        if (style.empty()) return message("Decorate a few blocks yourself, select it all and press Learn first.");

        // Work out every position before placing anything.
        std::vector<std::pair<CCPoint, Props>> targets;
        std::set<Cell> used;
        for (auto obj : this->selection()) {
            if (obj->m_objectType != GameObjectType::Solid) continue;
            if (!used.insert(cell(obj->getPosition())).second) continue;
            targets.emplace_back(obj->getPosition(), parse(std::string(obj->getSaveString(m_editorLayer))));
        }
        if (targets.empty()) return message("Select the blocks you want decorated first.");
        if (targets.size() > 1000) return message("Too many blocks. Select 1000 or fewer.");

        auto solid = this->solidCells();
        int skipped = 0;

        for (auto const& [pos, block] : targets) {
            int mask = openSides(solid, pos);
            std::vector<Piece> const* list = nullptr;
            int quarters = 0;
            // Use the same shape if it was taught, otherwise rotate one that was.
            for (; quarters < 4; quarters++) {
                auto found = style.find(turn(mask, (4 - quarters) % 4));
                if (found != style.end()) {
                    list = &found->second;
                    break;
                }
            }
            if (!list) {
                skipped++;
                continue;
            }

            for (auto const& piece : *list) {
                float dx = piece.dx, dy = piece.dy;
                for (int i = 0; i < quarters; i++) {
                    float old = dx;
                    dx = dy;
                    dy = -old;
                }
                auto props = parse(piece.data);
                write(props, "2", read(block, "2") + dx);
                write(props, "3", read(block, "3") + dy);
                if (quarters) write(props, "6", read(props, "6") + 90.f * quarters);

                std::string data;
                for (auto const& [k, v] : props) data += k + "," + v + ",";
                data.pop_back();

                auto made = m_editorLayer->createObjectsFromString(data, true, true);
                if (!made) continue;
                for (auto obj : CCArrayExt<GameObject*>(made)) {
                    m_editorLayer->addToGroup(obj, DECO_GROUP, false);
                }
            }
        }
        this->deselectAll();

        Notification::create(fmt::format(
            "Decorated {} blocks, skipped {}", targets.size() - skipped, skipped))->show();
    }
};
