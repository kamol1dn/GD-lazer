#pragma once

#include "../core/Easing.hpp"
#include "../core/RoundedBox.hpp"
#include "../core/ScrollArea.hpp"
#include "SettingsRows.hpp"

#include <Geode/Geode.hpp>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace lazer {

class GDOptions;

// osu!'s settings panel (osu.Game/Overlays/SettingsPanel.cs): slides in from
// the left under the toolbar, a sidebar of the sections (icons and names; just
// icons where the screen is narrow), a header that scrolls away leaving the
// search box pinned, and sections that scroll smoothly, the one being read lit
// in the sidebar and the others dimmed.
class SettingsOverlay : public cocos2d::CCNode, public cocos2d::CCTouchDelegate {
public:
    // `topInset`: height reserved at the top (the toolbar stays usable).
    static SettingsOverlay* create(float topInset);

    // Build the content. `sections` is filled by the caller via addSection / add*.
    void beginSection(std::string const& name, char const* icon);
    void addSubsection(std::string const& title);
    void addRow(SettingsRow* row);
    void finish();

    // Keep an object alive as long as the overlay (e.g. the hidden GD options layer).
    void keepAlive(std::shared_ptr<void> obj) { m_keepAlive.push_back(std::move(obj)); }

    float rowWidth() const { return m_rowWidth; }
    float k() const { return m_k; }

    void open();
    void close();
    bool isOpen() const { return m_open; }
    // Escape: clears the search first, then closes. Returns true if handled.
    bool back();

    void update(float dt) override;
    void onEnter() override;
    void onExit() override;
    bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent*) override;
    void ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent*) override;
    void ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent*) override;
    void ccTouchCancelled(cocos2d::CCTouch* touch, cocos2d::CCEvent*) override;

protected:
    bool init(float topInset);
    void layout();
    void applyFilter(std::string const& query, bool resetScroll = true);
    // Rows whose applicability or height changed since the last layout.
    bool layoutChanged();
    SettingsRow* rowAt(cocos2d::CCPoint world);
    // The section under a point in the list, or -1.
    int sectionAt(cocos2d::CCPoint world);
    // Below the pinned search bar, inside the panel.
    bool inList(cocos2d::CCPoint world);
    int sidebarButtonAt(cocos2d::CCPoint world);
    bool overBack(cocos2d::CCPoint world);
    void scrollToSection(int index);
    void updateSidebar(float dt, bool interactive, cocos2d::CCPoint mouse);
    void updateTooltip(float dt, SettingsRow* hovered);

    struct Section {
        std::string name;
        char const* icon;
        std::vector<SettingsRow*> rows; // header first
        RoundedBox* separator = nullptr;
        RoundedBox* dim = nullptr;
        cocos2d::CCNode* sidebarButton = nullptr;
        cocos2d::CCLabelBMFont* sidebarIcon = nullptr;
        cocos2d::CCLabelBMFont* sidebarLabel = nullptr;
        RoundedBox* sidebarHover = nullptr;
        RoundedBox* indicator = nullptr;
        float top = 0;
        float bottom = 0;
        bool visible = true;
        Tweened<float> dimAlpha {0.8f};
        Tweened<float> selected {0.f};
        Tweened<float> hovered {0.f};
        Tweened<float> indicatorHeight {4.f};
    };

    float m_k = 1;
    float m_topInset = 0;
    float m_height = 0;
    bool m_wideSidebar = false;
    float m_sidebarWidth = 0;
    float m_sidebarExpandedWidth = 0;
    float m_sidebarButtonHeight = 0;
    float m_panelWidth = 0;
    float m_rowWidth = 0;
    float m_padLeft = 0;
    float m_padRight = 0;
    float m_expandableHeight = 0; // the title and subtitle, scrolling away
    float m_fixedHeight = 0;      // the search bar, pinned

    bool m_open = false;
    bool m_openedOnce = false;
    float m_sidebarFadeTime = 0;
    std::vector<Section> m_sections;
    std::vector<float> m_layoutKey; // what the last layout was based on, see layoutChanged()
    int m_currentSection = -1;
    // SectionsContainer.lastClickedSection: stays selected until the user scrolls.
    int m_lastClicked = -1;
    float m_lastClickTarget = 0;

    cocos2d::CCLayerColor* m_dim = nullptr;
    cocos2d::CCNode* m_root = nullptr;
    cocos2d::CCNode* m_sidebar = nullptr;
    RoundedBox* m_sidebarBg = nullptr;
    ScrollArea* m_scroll = nullptr;
    cocos2d::CCNode* m_searchBar = nullptr;
    RoundedBox* m_headerBg = nullptr;
    geode::TextInput* m_search = nullptr;
    cocos2d::CCNode* m_tooltip = nullptr;

    Tweened<float> m_slide {0.f};      // 0 = hidden, 1 = shown
    Tweened<float> m_sidebarExpand {0.f};

    // Touch state.
    SettingsRow* m_pressedRow = nullptr;
    bool m_rowDragging = false;
    int m_pressedSection = -1; // a touch on a dimmed section: scrolls there
    SettingsRow* m_hoveredRow = nullptr;
    int m_pressedSidebar = -1;
    cocos2d::CCNode* m_backButton = nullptr;
    cocos2d::CCLabelBMFont* m_backIcon = nullptr;
    cocos2d::CCLabelBMFont* m_backLabel = nullptr;
    bool m_backHovered = false;
    bool m_pressedBack = false;
    int m_hoveredSidebar = -1;
    bool m_scrollDragging = false;
    cocos2d::CCPoint m_touchStart;
    cocos2d::CCPoint m_lastTouch;
    float m_dragVelocity = 0;

    std::vector<std::shared_ptr<void>> m_keepAlive;
    SettingsRow* m_tooltipRow = nullptr;
    float m_tooltipTimer = 0;
};

} // namespace lazer
