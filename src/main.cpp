#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <cmath>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace geode::prelude;

// Everything this mod adds goes in this group, so Clear can find it again.
constexpr int DECO_GROUP = 9999;

// Color channels the mod uses.
constexpr int FILL = 901;
constexpr int LINE = 902;
constexpr int GLOW = 903;

// Game object IDs.
constexpr int SQUARE = 211;        // solid square
constexpr int SIDE_GLOW = 1011;    // gradient, bright at the bottom

// Game layer numbers.
constexpr int BEHIND = 1;
constexpr int FRONT = 5;

struct Theme {
    char const* name;
    ccColor3B background, ground, fill, line, glow;
    bool triangles;
};

static Theme const THEMES[] = {
    { "Purple", { 14, 0, 24 }, { 8, 0, 16 },  { 28, 0, 48 }, { 225, 130, 255 }, { 165, 0, 255 },  false },
    { "Blue",  { 12, 14, 30 }, { 8, 10, 24 },  { 10, 16, 70 }, { 130, 175, 255 }, { 40, 80, 255 },   false },
    { "Hell",  { 35, 0, 0 },   { 20, 0, 0 },  { 8, 0, 0 },  { 255, 25, 0 },    { 255, 0, 0 },   true },
    { "Glow",  { 30, 30, 40 }, { 15, 15, 25 }, { 0, 0, 0 }, { 255, 255, 255 }, { 255, 255, 255 }, false },
    { "Ice",   { 10, 35, 65 }, { 5, 20, 45 }, { 0, 10, 25 }, { 190, 240, 255 }, { 60, 180, 255 }, false },
    { "Neon",  { 15, 0, 35 },  { 10, 0, 25 }, { 5, 0, 10 }, { 255, 0, 220 },   { 160, 0, 255 }, false },
    { "Toxic", { 5, 25, 5 },   { 0, 15, 0 },  { 0, 8, 0 },  { 140, 255, 0 },   { 60, 255, 0 },  true },
};
constexpr int THEME_COUNT = 7;

using Cell = std::pair<int, int>;

static Cell cell(CCPoint p) {
    return { static_cast<int>(std::lround(p.x)), static_cast<int>(std::lround(p.y)) };
}

// Read one value out of the game's "key,value,key,value" object string.
static float readKey(std::string const& data, std::string const& key) {
    auto parts = utils::string::split(data, ",");
    for (size_t i = 0; i + 1 < parts.size(); i += 2) {
        if (parts[i] == key) return utils::numFromString<float>(parts[i + 1]).unwrapOr(0.f);
    }
    return 0.f;
}

struct $modify(DecoEditorUI, EditorUI) {
    struct Fields {
        int theme = 0;
    };

    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        this->addChild(menu, 100);
        auto size = CCDirector::get()->getWinSize();

        auto add = [&](char const* text, cocos2d::SEL_MenuHandler handler, float y) {
            auto button = CCMenuItemSpriteExtra::create(ButtonSprite::create(text), this, handler);
            button->setPosition({35.f, size.height / 2 + y});
            button->setScale(.6f);
            button->m_baseScale = .6f;
            menu->addChild(button);
        };
        add("Deco", menu_selector(DecoEditorUI::onDeco), 45.f);
        add("Theme", menu_selector(DecoEditorUI::onTheme), 10.f);
        add("Clear", menu_selector(DecoEditorUI::onClear), -25.f);
        return true;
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

    void paint(int channel, ccColor3B color, bool blending, float opacity) {
        auto action = m_editorLayer->m_levelSettings->m_effectManager->getColorAction(channel);
        if (!action) return;
        action->m_color = color;
        action->m_fromColor = color;
        action->m_toColor = color;
        action->m_blending = blending;
        action->m_fromOpacity = opacity;
        action->m_toOpacity = opacity;
    }

    void applyColors() {
        auto const& theme = THEMES[m_fields->theme];
        this->paint(1000, theme.background, false, 1.f);
        this->paint(1001, theme.ground, false, 1.f);
        this->paint(1009, theme.ground, false, 1.f);
        this->paint(1002, theme.line, true, 1.f);
        this->paint(FILL, theme.fill, false, 1.f);
        this->paint(LINE, theme.line, false, 1.f);
        this->paint(GLOW, theme.glow, true, .55f);
        m_editorLayer->levelSettingsUpdated();
    }

    void onTheme(CCObject*) {
        m_fields->theme = (m_fields->theme + 1) % THEME_COUNT;
        this->applyColors();
        Notification::create(fmt::format("{} theme", THEMES[m_fields->theme].name))->show();
    }

    void onClear(CCObject*) {
        std::vector<GameObject*> old;
        for (auto obj : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (obj->belongsToGroup(DECO_GROUP)) old.push_back(obj);
        }
        this->deselectAll();
        for (auto obj : old) this->deleteObject(obj, true);
    }

    void place(int id, float x, float y, float rotation, float sx, float sy, int channel, int layer, int order) {
        auto data = fmt::format(
            "1,{},2,{},3,{},6,{},21,{},24,{},25,{},128,{},129,{},121,1",
            id, x, y, rotation, channel, layer, order, sx, sy);
        auto made = m_editorLayer->createObjectsFromString(data, true, true);
        if (!made) return;
        for (auto obj : CCArrayExt<GameObject*>(made)) {
            m_editorLayer->addToGroup(obj, DECO_GROUP, false);
        }
    }

    void line(float x, float y, float rotation, float length, float thickness, int order) {
        this->place(SQUARE, x, y, rotation, length / 30.f, thickness / 30.f, LINE, FRONT, order);
    }

    void box(float x, float y, float size, float rotation) {
        float radians = rotation * 3.14159265f / 180.f;
        for (int i = 0; i < 4; i++) {
            float angle = radians + i * 1.57079633f;
            this->line(x + std::sin(angle) * size / 2, y + std::cos(angle) * size / 2,
                rotation + 90.f * i, size, 1.5f, 3);
        }
    }

    // A line given as if it were on the top side, then turned clockwise to the real side.
    void sideLine(float x, float y, float dx, float dy, float rotation, float length, int side) {
        for (int i = 0; i < side; i++) {
            float old = dx;
            dx = dy;
            dy = -old;
        }
        this->line(x + dx, y + dy, rotation + 90.f * side, length, 2.f, 4);
    }

    void onDeco(CCObject*) {
        auto const& theme = THEMES[m_fields->theme];

        std::set<Cell> solid;
        std::set<Cell> decorated;
        for (auto obj : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (obj->m_objectType == GameObjectType::Solid) solid.insert(cell(obj->getPosition()));
            // Our fill square marks a block that already has deco.
            if (obj->m_objectID == SQUARE && obj->belongsToGroup(DECO_GROUP)) {
                decorated.insert(cell(obj->getPosition()));
            }
        }

        // Collect every target before placing anything.
        std::vector<std::pair<CCPoint, std::string>> targets;
        for (auto obj : this->selection()) {
            if (obj->m_objectType != GameObjectType::Solid) continue;
            if (!decorated.insert(cell(obj->getPosition())).second) continue;
            targets.emplace_back(obj->getPosition(), std::string(obj->getSaveString(m_editorLayer)));
        }
        // Spikes get a colored outline drawn over them. Their hitboxes don't change.
        std::vector<std::string> spikes;
        for (auto obj : this->selection()) {
            if (obj->m_objectID == 8 && !obj->belongsToGroup(DECO_GROUP)) {
                spikes.emplace_back(std::string(obj->getSaveString(m_editorLayer)));
            }
        }

        if (targets.empty() && spikes.empty()) {
            FLAlertLayer::create("Easy Deco", "Select some blocks or spikes to decorate.", "OK")->show();
            return;
        }
        if (targets.size() > 1000) {
            FLAlertLayer::create("Easy Deco", "Too many blocks. Select 1000 or fewer.", "OK")->show();
            return;
        }

        this->applyColors();

        for (auto const& [pos, data] : targets) {
            float x = readKey(data, "2");
            float y = readKey(data, "3");

            this->place(SQUARE, x, y, 0, 1, 1, FILL, FRONT, 1);

            // Sides: 0 up, 1 right, 2 down, 3 left.
            static float const DX[] = { 0, 30, 0, -30 };
            static float const DY[] = { 30, 0, -30, 0 };
            bool open[4];
            for (int i = 0; i < 4; i++) {
                open[i] = !solid.contains(cell(ccp(pos.x + DX[i], pos.y + DY[i])));
            }

            // Inside pattern, picked by position so it varies but stays the same each time.
            auto at = cell(ccp(pos.x / 30.f, pos.y / 30.f));
            switch (std::abs(at.first * 3 + at.second * 5) % 4) {
                case 0: // nested boxes
                    this->box(x, y, 20, 0);
                    this->place(SQUARE, x, y, 0, .2f, .2f, LINE, FRONT, 3);
                    break;
                case 1: // circuit traces toward neighboring blocks
                    this->box(x, y, 9, 0);
                    for (int i = 0; i < 4; i++) {
                        if (!open[i]) this->sideLine(x, y, 0, 10, 90, 10, i);
                    }
                    break;
                case 2: // diamond
                    this->box(x, y, 13, 45);
                    break;
                default: // bars
                    this->line(x, y + 5, 0, 17, 2, 2);
                    this->line(x, y - 5, 0, 17, 2, 2);
                    break;
            }

            for (int i = 0; i < 4; i++) {
                if (!open[i]) continue;
                this->sideLine(x, y, 0, 14, 0, 30, i);
                this->place(SIDE_GLOW, x + DX[i] * .85f, y + DY[i] * .85f, 90.f * i,
                    i % 2 ? .7f : 1.f, i % 2 ? .7f : .7f, GLOW, BEHIND, 1);

                if (theme.triangles) {
                    // An outline triangle pointing away from the block.
                    this->sideLine(x, y, 0, 17, 0, 14, i);
                    this->sideLine(x, y, -3.5f, 23, -59.7f, 14, i);
                    this->sideLine(x, y, 3.5f, 23, 59.7f, 14, i);
                }
            }

            // Fake 3D: side faces and a back edge, pushed up and to the right.
            constexpr float DEPTH = 8.f;
            if (open[0]) {
                this->place(SQUARE, x + DEPTH / 2, y + 15 + DEPTH / 2, 0, 1, DEPTH / 30, GLOW, FRONT, 0);
                this->line(x + DEPTH, y + 14 + DEPTH, 0, 30, 1.5f, 4);
            }
            if (open[1]) {
                this->place(SQUARE, x + 15 + DEPTH / 2, y + DEPTH / 2, 0, DEPTH / 30, 1, GLOW, FRONT, 0);
                this->line(x + 14 + DEPTH, y + DEPTH, 90, 30, 1.5f, 4);
            }
            float const slant = DEPTH * 1.414f;
            if (open[0] && open[3]) this->line(x - 14 + DEPTH / 2, y + 14 + DEPTH / 2, -45, slant, 1.5f, 4);
            if (open[0] && open[1]) this->line(x + 14 + DEPTH / 2, y + 14 + DEPTH / 2, -45, slant, 1.5f, 4);
            if (open[2] && open[1]) this->line(x + 14 + DEPTH / 2, y - 14 + DEPTH / 2, -45, slant, 1.5f, 4);
        }
        for (auto const& data : spikes) {
            float x = readKey(data, "2");
            float y = readKey(data, "3");
            float turn = readKey(data, "6");
            bool flipped = readKey(data, "5") != 0.f;

            // Left and right sides of the triangle, turned to match the spike.
            for (float side : { -1.f, 1.f }) {
                float dx = 7.f * side;
                float dy = 0.f;
                float angle = 63.4f * side;
                if (flipped) angle = -angle;
                float radians = turn * 3.14159265f / 180.f;
                float rx = dx * std::cos(radians) + dy * std::sin(radians);
                float ry = -dx * std::sin(radians) + dy * std::cos(radians);
                this->line(x + rx, y + ry, angle + turn, 33, 2, 5);
            }
            this->place(SIDE_GLOW, x, y, turn + (flipped ? 180.f : 0.f), .8f, .8f, GLOW, BEHIND, 1);
        }
        this->deselectAll();

        Notification::create(fmt::format("{}: decorated {} blocks", theme.name, targets.size()))->show();
    }
};
