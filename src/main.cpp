#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <cmath>
#include <set>
#include <utility>
#include <vector>

using namespace geode::prelude;

// Everything this mod adds goes in this group, so Clear can find it again.
constexpr int DECO_GROUP = 9999;

constexpr int OUTLINE_ID = 467; // edge line
constexpr int GLOW_ID = 503;    // edge glow
constexpr int INNER_ID = 211;   // plain square

struct $modify(DecoEditorUI, EditorUI) {
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        this->addChild(menu, 100);

        auto size = CCDirector::get()->getWinSize();
        auto deco = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Deco"), this, menu_selector(DecoEditorUI::onDeco));
        deco->setPosition({35.f, size.height / 2 + 25.f});
        deco->setScale(.7f);
        deco->m_baseScale = .7f;
        menu->addChild(deco);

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

    void place(int id, CCPoint pos, float rotation, float scale) {
        auto obj = m_editorLayer->createObject(id, pos, true);
        if (!obj) return;
        if (rotation != 0.f) obj->setRotation(rotation);
        if (scale != 1.f) {
            obj->updateCustomScaleX(scale);
            obj->updateCustomScaleY(scale);
        }
        m_editorLayer->addToGroup(obj, DECO_GROUP, false);
    }

    static std::pair<int, int> cell(CCPoint p) {
        return { static_cast<int>(std::lround(p.x)), static_cast<int>(std::lround(p.y)) };
    }

    void onClear(CCObject*) {
        this->clearDeco();
    }

    void onDeco(CCObject*) {
        this->clearDeco();

        // Use the selected blocks, or every block if nothing is selected.
        auto selected = this->getSelectedObjects();
        bool useSelection = selected && selected->count() > 0;
        auto source = useSelection ? selected : m_editorLayer->m_objects;

        std::set<std::pair<int, int>> solid;
        for (auto obj : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (obj->m_objectType == GameObjectType::Solid) solid.insert(cell(obj->getPosition()));
        }

        // Copy first: placing objects changes the level's object list.
        std::vector<CCPoint> blocks;
        for (auto obj : CCArrayExt<GameObject*>(source)) {
            if (obj->m_objectType == GameObjectType::Solid) blocks.push_back(obj->getPosition());
        }
        if (blocks.size() > 3000) {
            FLAlertLayer::create("Easy Deco", "Too many blocks. Select 3000 or fewer.", "OK")->show();
            return;
        }

        struct Side { float dx, dy, rotation; };
        constexpr Side sides[] = { {0, 30, 0}, {30, 0, 90}, {0, -30, 180}, {-30, 0, 270} };

        for (auto pos : blocks) {
            bool buried = true;
            for (auto side : sides) {
                auto next = ccp(pos.x + side.dx, pos.y + side.dy);
                if (solid.contains(cell(next))) continue;
                buried = false;
                this->place(OUTLINE_ID, pos, side.rotation, 1.f);
                this->place(GLOW_ID, next, side.rotation, 1.f);
            }
            if (buried) this->place(INNER_ID, pos, 0.f, .5f);
        }

        Notification::create(fmt::format("Decorated {} blocks", blocks.size()))->show();
    }
};
