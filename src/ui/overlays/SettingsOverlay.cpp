#include "SettingsOverlay.hpp"

#include "../../audio/Sfx.hpp"
#include "../core/Text.hpp"
#include "../core/Theme.hpp"
#include "FormRows.hpp"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <sstream>

using namespace geode::prelude;

namespace lazer {

namespace {
    // SettingsPanel.cs / SettingsSidebar.cs / SettingsSection.cs, osu! px.
    constexpr float TRANSITION = 600.f;
    constexpr float PANEL_WIDTH = 400.f;
    constexpr float SIDEBAR_WIDTH = 60.f;           // SettingsSidebar.CONTRACTED_WIDTH
    constexpr float SIDEBAR_EXPANDED_WIDTH = 170.f; // SettingsSidebar.EXPANDED_WIDTH
    constexpr float SIDEBAR_BUTTON_HEIGHT = 46.f;   // SidebarIconButton
    constexpr float CONTENT_PADDING_LEFT = 12.f;    // SettingsPanel.CONTENT_PADDING
    constexpr float CONTENT_PADDING_RIGHT = 22.f;   // (room for the revert button)
    constexpr float SEARCH_HEIGHT = 35.f;           // SearchTextBox
    constexpr float SEARCH_PADDING = 6.f;           // the fixed header's vertical padding
    constexpr float SECTION_BORDER = 2.f;           // SettingsSection.border_size
    constexpr float SECTION_PADDING_TOP = 24.f;
    constexpr float SECTION_PADDING_BOTTOM = 40.f;
    constexpr float SECTION_HEADER = 36.f;          // header_size + 6
    constexpr float ITEM_SPACING = 4.f;             // SettingsSection.ITEM_SPACING_V2
    constexpr float INACTIVE_ALPHA = 0.8f;          // SettingsSection.inactive_alpha
    constexpr float SCROLL_Y_CENTRE = 0.1f;         // SectionsContainer.scroll_y_centre
    constexpr float DIM_ALPHA = 0.45f;
    constexpr float TOOLTIP_DELAY = 0.f; // straight away: no waiting to learn what a row does

    GLubyte toByte(float a) { return static_cast<GLubyte>(std::clamp(a, 0.f, 1.f) * 255.f); }

    std::string lower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
        return s;
    }

    bool nodeContains(CCNode* node, CCPoint world) {
        auto local = node->convertToNodeSpace(world);
        auto size = node->getContentSize();
        return local.x >= 0 && local.y >= 0 && local.x <= size.width && local.y <= size.height;
    }

    // GD descriptions use colour tags like <cy>...</c>; strip them for plain text.
    std::string stripTags(std::string s) {
        std::string out;
        for (size_t i = 0; i < s.size(); i++) {
            if (s[i] == '<') {
                auto end = s.find('>', i);
                if (end != std::string::npos && end - i <= 4) { i = end; continue; }
            }
            out += s[i];
        }
        return out;
    }

    std::vector<std::string> words(std::string const& query) {
        std::vector<std::string> out;
        std::istringstream in(query);
        std::string word;
        while (in >> word) out.push_back(word);
        return out;
    }

    ccColor3B lerp3(ccColor3B a, ccColor3B b, float t) {
        auto c = theme::lerp({a.r, a.g, a.b, 255}, {b.r, b.g, b.b, 255}, t);
        return {c.r, c.g, c.b};
    }
}

SettingsOverlay* SettingsOverlay::create(float topInset) {
    auto ret = new SettingsOverlay();
    if (ret->init(topInset)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool SettingsOverlay::init(float topInset) {
    if (!CCNode::init()) return false;
    auto win = CCDirector::sharedDirector()->getWinSize();
    this->setContentSize(win);

    m_k = unitScale();
    m_topInset = topInset;
    m_panelWidth = PANEL_WIDTH * m_k;
    m_sidebarExpandedWidth = SIDEBAR_EXPANDED_WIDTH * m_k;
    // osu!'s sidebar is always expanded. Where that would cover more than about
    // half the screen (phones in landscape, a big UI scale), it stays icons only.
    m_wideSidebar = (SIDEBAR_EXPANDED_WIDTH + PANEL_WIDTH) * m_k <= win.width * 0.48f;
    m_sidebarWidth = m_wideSidebar ? m_sidebarExpandedWidth : SIDEBAR_WIDTH * m_k;
    m_sidebarExpand.set(m_wideSidebar ? 1.f : 0.f);
    m_padLeft = CONTENT_PADDING_LEFT * m_k;
    m_padRight = CONTENT_PADDING_RIGHT * m_k;
    m_rowWidth = m_panelWidth - m_padLeft - m_padRight;
    m_height = win.height - topInset;
    float height = m_height;

    m_dim = CCLayerColor::create({0, 0, 0, 0});
    m_dim->setContentSize(win);
    this->addChild(m_dim, 0);

    m_root = CCNode::create();
    this->addChild(m_root, 1);

    auto panelBg = CCLayerColor::create(theme::BACKGROUND4);
    panelBg->setContentSize({m_panelWidth, height});
    panelBg->setPosition({m_sidebarWidth, 0});
    m_root->addChild(panelBg, 0);

    // --- scrolling content: the header (SettingsHeader: padding 20, "settings"
    // in 40, the subtitle in 18 Content2), then the sections ---
    m_scroll = ScrollArea::create({m_panelWidth, height});
    m_scroll->setPosition({m_sidebarWidth, 0});
    m_root->addChild(m_scroll, 1);

    auto title = makeText("settings", Weight::Regular, 40 * m_k);
    title->setAnchorPoint({0, 1});
    title->setPosition({m_padLeft, -20 * m_k});
    m_scroll->content()->addChild(title, 1);
    auto subtitle = makeText("change the way Geometry Dash behaves", Weight::Regular, 18 * m_k);
    subtitle->setColor(theme::CONTENT2);
    subtitle->setAnchorPoint({0, 1});
    subtitle->setPosition({m_padLeft, -66 * m_k});
    m_scroll->content()->addChild(subtitle, 1);
    m_expandableHeight = 108 * m_k;
    m_fixedHeight = (SEARCH_HEIGHT + SEARCH_PADDING * 2) * m_k;

    // --- the pinned search bar (the sections container's FixedHeader) and its
    // Background5 backdrop, which fades in as the header scrolls away ---
    m_headerBg = RoundedBox::create({m_panelWidth, 1}, 0, theme::BACKGROUND5);
    m_headerBg->setAnchorPoint({0, 0});
    m_headerBg->setPositionX(m_sidebarWidth);
    m_root->addChild(m_headerBg, 2);

    m_searchBar = CCNode::create();
    m_searchBar->setContentSize({m_panelWidth, m_fixedHeight});
    m_searchBar->setPositionX(m_sidebarWidth);
    m_root->addChild(m_searchBar, 2);

    // FocusedTextBox: Background5 focused or not, radius 5, no border.
    float searchH = SEARCH_HEIGHT * m_k;
    auto searchBg = RoundedBox::create({m_rowWidth, searchH}, 5 * m_k, theme::BACKGROUND5);
    searchBg->setAnchorPoint({0, 0});
    searchBg->setPosition({m_padLeft, SEARCH_PADDING * m_k});
    m_searchBar->addChild(searchBg, 1);

    // BasicSearchTextBox: the search icon, 20, margin right 10.
    auto searchIcon = makeIcon(icon::SEARCH, 20 * m_k);
    searchIcon->setPosition({m_padLeft + m_rowWidth - 20 * m_k, SEARCH_PADDING * m_k + searchH / 2});
    m_searchBar->addChild(searchIcon, 2);

    // Geode's text input, with our font and without its GD-styled background.
    constexpr float inputScale = 0.48f;
    m_search = TextInput::create((m_rowWidth - 45 * m_k) / inputScale, "type to search", "outfit-regular.fnt"_spr);
    // GD's own character filter drops punctuation: allow everything typeable.
    m_search->setCommonFilter(CommonFilter::Any);
    m_search->hideBG();
    m_search->setAlignment(Label::Alignment::Left);
    m_search->setScale(inputScale);
    m_search->setAnchorPoint({0, 0.5f});
    m_search->setPosition({m_padLeft + 10 * m_k, SEARCH_PADDING * m_k + searchH / 2});
    m_search->setCallback([this](std::string const& text) { this->applyFilter(text); });
    m_searchBar->addChild(m_search, 2);

    // --- sidebar (SettingsSidebar.cs), drawn over the panel when expanded ---
    m_sidebar = CCNode::create();
    m_sidebar->setContentSize({m_sidebarWidth, height});
    m_root->addChild(m_sidebar, 3);

    m_sidebarBg = RoundedBox::create({m_sidebarWidth, height}, 0, theme::BACKGROUND5);
    m_sidebarBg->setAnchorPoint({0, 0});
    m_sidebarBg->setShadow(0, {0, 0, 0, 0});
    m_sidebar->addChild(m_sidebarBg, 0);

    // Back, at the bottom of the sidebar: phones can't press Escape, and tapping
    // beside the panel to close it isn't obvious.
    float size = SIDEBAR_BUTTON_HEIGHT * m_k;
    float iconX = (m_wideSidebar ? 37.5f : SIDEBAR_WIDTH / 2) * m_k;
    m_backButton = CCNode::create();
    m_backButton->setContentSize({m_sidebarExpandedWidth, size});
    m_backButton->setPosition({0, 10 * m_k});
    m_backIcon = makeIcon(icon::CHEVRON_LEFT, 20 * m_k);
    m_backIcon->setPosition({iconX, size / 2});
    m_backButton->addChild(m_backIcon);
    m_backLabel = makeText("back", Weight::Regular, 16 * m_k);
    m_backLabel->setAnchorPoint({0, 0.5f});
    m_backLabel->setPosition({55 * m_k, size / 2});
    m_backLabel->setOpacity(0);
    m_backButton->addChild(m_backLabel);
    m_sidebar->addChild(m_backButton, 1);

    m_tooltip = CCNode::create();
    m_tooltip->setVisible(false);
    this->addChild(m_tooltip, 10);

    this->setVisible(false);
    this->scheduleUpdate();
    return true;
}

void SettingsOverlay::onEnter() {
    CCNode::onEnter();
    CCDirector::sharedDirector()->getTouchDispatcher()->addTargetedDelegate(this, -140, true);
}

void SettingsOverlay::onExit() {
    CCDirector::sharedDirector()->getTouchDispatcher()->removeDelegate(this);
    g_overlayOpen = false;
    CCNode::onExit();
}

// ---------------------------------------------------------------------------
// Building

void SettingsOverlay::beginSection(std::string const& name, char const* icon) {
    Section s;
    s.name = name;
    s.icon = icon;

    // SettingsSection: a 2px Background6 separator on top, and a Background5
    // dim over the section while it isn't the current one.
    s.separator = RoundedBox::create({m_panelWidth, SECTION_BORDER * m_k}, 0, theme::BACKGROUND6);
    s.separator->setAnchorPoint({0, 1});
    m_scroll->content()->addChild(s.separator, 0);
    s.dim = RoundedBox::create({m_panelWidth, 1}, 0, theme::BACKGROUND5);
    s.dim->setAnchorPoint({0, 1});
    m_scroll->content()->addChild(s.dim, 5);

    auto header = SectionHeaderRow::create(name, m_rowWidth, m_k);
    m_scroll->content()->addChild(header, 1);
    s.rows.push_back(header);

    // SidebarIconButton: icon, the section's name at x 50 (+5 padding), and a
    // selection bar (4 wide, at 9 + 5) that grows when selected.
    float h = SIDEBAR_BUTTON_HEIGHT * m_k;
    auto button = CCNode::create();
    button->setContentSize({m_sidebarExpandedWidth, h});
    s.sidebarHover = RoundedBox::create({m_sidebarExpandedWidth, h}, 0, theme::LIGHT4);
    s.sidebarHover->setAnchorPoint({0, 0});
    s.sidebarHover->setOpacity(0);
    button->addChild(s.sidebarHover, 0);
    s.sidebarIcon = makeIcon(icon, 20 * m_k);
    s.sidebarIcon->setPosition({(m_wideSidebar ? 37.5f : SIDEBAR_WIDTH / 2) * m_k, h / 2});
    s.sidebarIcon->setColor(theme::rgb(theme::LIGHT3));
    button->addChild(s.sidebarIcon, 1);
    s.sidebarLabel = makeText(name, Weight::Regular, 16 * m_k);
    s.sidebarLabel->setAnchorPoint({0, 0.5f});
    s.sidebarLabel->setPosition({55 * m_k, h / 2});
    s.sidebarLabel->setColor(theme::rgb(theme::LIGHT3));
    button->addChild(s.sidebarLabel, 1);
    s.indicator = RoundedBox::create({4 * m_k, 4 * m_k}, 1.5f * m_k, theme::HIGHLIGHT1);
    s.indicator->setAnchorPoint({0, 0.5f});
    s.indicator->setPosition({14 * m_k, h / 2});
    s.indicator->setOpacity(0);
    button->addChild(s.indicator, 2);
    m_sidebar->addChild(button, 1);
    s.sidebarButton = button;
    s.indicatorHeight.set(4 * m_k);

    m_sections.push_back(std::move(s));
}

void SettingsOverlay::addSubsection(std::string const& title) {
    addRow(FormSubsectionHeaderRow::create(title, m_rowWidth, m_k));
}

void SettingsOverlay::addRow(SettingsRow* row) {
    if (!row || m_sections.empty()) return;
    m_scroll->content()->addChild(row, 1);
    m_sections.back().rows.push_back(row);
}

void SettingsOverlay::finish() {
    for (auto& s : m_sections) {
        size_t items = 0;
        for (auto r : s.rows) items += r->kind() == SettingsRow::Kind::Item;
        log::debug("Settings section '{}': {} rows", s.name, items);
    }
    // Phones: the buttons share the height when 46 each doesn't fit above "back".
    float room = m_height - SIDEBAR_BUTTON_HEIGHT * m_k - 20 * m_k;
    float bh = m_sidebarButtonHeight = std::min(SIDEBAR_BUTTON_HEIGHT * m_k, room / std::max<size_t>(1, m_sections.size()));
    for (auto& s : m_sections) {
        s.sidebarButton->setContentSize({m_sidebarExpandedWidth, bh});
        s.sidebarHover->setContentSize({m_sidebarExpandedWidth, bh});
        for (CCNode* n : {static_cast<CCNode*>(s.sidebarIcon), static_cast<CCNode*>(s.sidebarLabel), static_cast<CCNode*>(s.indicator)}) {
            n->setPositionY(bh / 2);
        }
    }
    applyFilter("", false); // lays out, leaving out rows that don't apply right now
}

void SettingsOverlay::layout() {
    float k = m_k;
    float y = m_expandableHeight + m_fixedHeight;
    int button = 0;
    for (auto& s : m_sections) {
        s.separator->setVisible(s.visible);
        s.dim->setVisible(s.visible);
        s.sidebarButton->setVisible(s.visible);
        if (!s.visible) {
            for (auto r : s.rows) r->setVisible(false);
            continue;
        }
        // Sidebar buttons from the top, in order, skipping hidden sections.
        s.sidebarButton->setPosition({0, m_height - m_sidebarButtonHeight * (button + 1)});
        button++;

        s.top = y;
        s.separator->setPosition({0, -y});
        y += SECTION_BORDER * k + SECTION_PADDING_TOP * k;
        bool first = true;
        for (auto r : s.rows) {
            if (!r->isVisible()) continue;
            if (!first && r->kind() != SettingsRow::Kind::SectionHeader) y += ITEM_SPACING * k;
            float h = r->getContentSize().height;
            r->setPosition({m_padLeft, -(y + h)});
            y += h;
            first = r->kind() == SettingsRow::Kind::SectionHeader;
        }
        y += SECTION_PADDING_BOTTOM * k;
        s.bottom = y;
        float dimTop = s.top + SECTION_BORDER * k;
        s.dim->setPosition({0, -dimTop});
        s.dim->setContentSize({m_panelWidth, y - dimTop});
    }
    m_scroll->setContentHeight(y);

    m_layoutKey.clear();
    for (auto& s : m_sections) {
        for (auto r : s.rows) m_layoutKey.push_back(r->applicable() ? r->getContentSize().height : -1.f);
    }
}

bool SettingsOverlay::layoutChanged() {
    size_t i = 0;
    for (auto& s : m_sections) {
        for (auto r : s.rows) {
            float key = r->applicable() ? r->getContentSize().height : -1.f;
            if (i >= m_layoutKey.size() || std::abs(m_layoutKey[i] - key) > 0.01f) return true;
            i++;
        }
    }
    return i != m_layoutKey.size();
}

// SearchContainer: the query is split into words, and a row shows when every
// word is found in its own text (name, keywords, description) or in its
// section's or subsection's name.
void SettingsOverlay::applyFilter(std::string const& queryRaw, bool resetScroll) {
    auto terms = words(lower(queryRaw));
    auto matches = [&](std::string const& hay) {
        for (auto& t : terms) {
            if (hay.find(t) == std::string::npos) return false;
        }
        return true;
    };
    for (auto& s : m_sections) {
        std::string sectionText = s.rows.front()->searchText();
        std::string subsectionText;
        bool anyItem = false;
        SettingsRow* subsection = nullptr;
        bool subsectionHasItem = false;

        auto closeSubsection = [&] {
            if (subsection) subsection->setVisible(subsectionHasItem);
        };
        for (size_t i = 1; i < s.rows.size(); i++) {
            auto r = s.rows[i];
            if (r->kind() == SettingsRow::Kind::SubsectionHeader) {
                closeSubsection();
                subsection = r;
                subsectionText = r->searchText();
                subsectionHasItem = false;
                continue;
            }
            bool match = r->applicable()
                && (terms.empty() || matches(sectionText + " " + subsectionText + " " + r->searchText() + " "
                                             + lower(stripTags(r->tooltip()))));
            r->setVisible(match);
            if (match) { anyItem = true; subsectionHasItem = true; }
        }
        closeSubsection();
        // A section with nothing to show goes (e.g. one whose GD options weren't found).
        s.visible = anyItem;
        s.rows.front()->setVisible(s.visible);
    }
    // SectionsContainer.InvalidateScrollPosition.
    m_lastClicked = -1;
    layout();
    if (resetScroll) m_scroll->scrollTo(0);
}

// ---------------------------------------------------------------------------
// Open / close

void SettingsOverlay::open() {
    if (m_open) return;
    m_open = true;
    this->setVisible(true);
    for (auto& s : m_sections) {
        for (auto r : s.rows) r->refresh();
    }
    // SettingsPanel.PopIn
    sfx::play(sfx::sound::SETTINGS_POP_IN);
    m_slide.to(1.f, TRANSITION, Easing::OutQuint);
    // The sidebar's buttons fade in one after another, the first time (loadSidebarButtons).
    if (!m_openedOnce) {
        m_openedOnce = true;
        m_sidebarFadeTime = 0;
    }
}

void SettingsOverlay::close() {
    if (!m_open) return;
    m_open = false;
    sfx::play(sfx::sound::OVERLAY_POP_OUT);
    m_slide.to(0.f, TRANSITION, Easing::OutQuint);
    if (m_hoveredRow) { m_hoveredRow->setHovered(false); m_hoveredRow = nullptr; }
    m_tooltip->setVisible(false);
    // Drop keyboard focus from the search box.
    m_search->unfocus();
}

bool SettingsOverlay::back() {
    if (!m_open) return false;
    if (!std::string(m_search->getString()).empty()) {
        m_search->setString("", true);
        return true;
    }
    close();
    return true;
}

// ---------------------------------------------------------------------------
// Hit testing

bool SettingsOverlay::inList(CCPoint world) {
    if (!m_scroll->containsWorldPoint(world)) return false;
    return m_searchBar->convertToNodeSpace(world).y < 0;
}

int SettingsOverlay::sectionAt(CCPoint world) {
    if (!inList(world)) return -1;
    float y = -m_scroll->content()->convertToNodeSpace(world).y;
    for (size_t i = 0; i < m_sections.size(); i++) {
        auto& s = m_sections[i];
        if (s.visible && y >= s.top && y < s.bottom) return int(i);
    }
    return -1;
}

SettingsRow* SettingsOverlay::rowAt(CCPoint world) {
    // SettingsSection.ShouldBeConsideredForInput: only the current section's rows.
    int section = sectionAt(world);
    if (section < 0 || section != m_currentSection) return nullptr;
    for (auto r : m_sections[section].rows) {
        if (!r->isVisible() || r->kind() != SettingsRow::Kind::Item) continue;
        auto local = r->convertToNodeSpace(world);
        auto size = r->getContentSize();
        // The revert button sits in the padding right of the row.
        if (local.x >= 0 && local.y >= 0 && local.x <= size.width + m_padRight && local.y <= size.height) return r;
    }
    return nullptr;
}

bool SettingsOverlay::overBack(CCPoint world) {
    auto local = m_backButton->convertToNodeSpace(world);
    float w = m_sidebarWidth + (m_sidebarExpandedWidth - m_sidebarWidth) * m_sidebarExpand.get();
    return local.x >= 0 && local.y >= 0 && local.x <= w && local.y <= m_backButton->getContentSize().height;
}

int SettingsOverlay::sidebarButtonAt(CCPoint world) {
    for (size_t i = 0; i < m_sections.size(); i++) {
        auto b = m_sections[i].sidebarButton;
        if (!b->isVisible()) continue;
        auto local = b->convertToNodeSpace(world);
        float w = m_sidebarWidth + (m_sidebarExpandedWidth - m_sidebarWidth) * m_sidebarExpand.get();
        if (local.x >= 0 && local.y >= 0 && local.x <= w && local.y <= b->getContentSize().height) return int(i);
    }
    return -1;
}

// SectionsContainer.ScrollTo: the section's top 10% down the view (or the end
// of the list), and it stays selected until the user scrolls.
void SettingsOverlay::scrollToSection(int index) {
    if (index < 0 || index >= int(m_sections.size()) || !m_sections[index].visible) return;
    // The section's top goes right under the pinned search bar. osu! leaves a
    // tenth of the panel above it (the end of the section before, dimmed),
    // which reads as an empty strip here.
    float target = m_sections[index].top - m_fixedHeight;
    target = std::clamp(target, 0.f, m_scroll->maxScroll());
    m_scroll->scrollTo(target);
    m_lastClicked = index;
    m_lastClickTarget = target;
}

// ---------------------------------------------------------------------------
// Frame update

void SettingsOverlay::updateTooltip(float dt, SettingsRow* hovered) {
    if (!hovered || hovered->tooltip().empty() || m_scrollDragging) {
        m_tooltipRow = nullptr;
        m_tooltipTimer = 0;
        m_tooltip->setVisible(false);
        return;
    }
    if (hovered != m_tooltipRow) {
        m_tooltipRow = hovered;
        m_tooltipTimer = 0;
        m_tooltip->setVisible(false);
        m_tooltip->removeAllChildren();

        auto text = makeWrappedText(stripTags(hovered->tooltip()), 15 * m_k, 260 * m_k, theme::CONTENT1);
        float pad = 8 * m_k;
        auto size = text->getContentSize();
        auto box = RoundedBox::create({size.width + pad * 2, size.height + pad * 2}, 5 * m_k, theme::BACKGROUND6);
        box->setAnchorPoint({0, 1});
        box->setShadow(6 * m_k, {0, 0, 0, 90});
        text->setPosition({pad, size.height + pad});
        box->addChild(text);
        m_tooltip->addChild(box);
        m_tooltip->setContentSize(box->getContentSize());
    }
    m_tooltipTimer += dt;
    if (m_tooltipTimer >= TOOLTIP_DELAY) {
        auto win = CCDirector::sharedDirector()->getWinSize();
        auto mouse = geode::cocos::getMousePos();
        auto size = m_tooltip->getContentSize();
        float x = std::min(mouse.x + 10 * m_k, win.width - size.width - 4 * m_k);
        float y = std::max(mouse.y - 10 * m_k, size.height + 4 * m_k);
        m_tooltip->setPosition({x, y});
        m_tooltip->setVisible(true);
    }
}

void SettingsOverlay::updateSidebar(float dt, bool interactive, CCPoint mouse) {
    // Narrow screens: the icon sidebar expands while hovered (desktop only).
#ifdef GEODE_IS_MOBILE
    // Touchscreens have no hover: the "mouse" stays where the last tap was, so
    // the sidebar would stay open over the settings. Keep it to icons.
    bool overSidebar = false;
#else
    bool overSidebar = !m_wideSidebar && interactive && nodeContains(m_sidebar, mouse);
#endif
    if (!m_wideSidebar && overSidebar != (m_sidebarExpand.target() > 0.5f)) {
        m_sidebarExpand.to(overSidebar ? 1.f : 0.f, 500, Easing::OutQuint);
    }
    m_sidebarExpand.update(dt);
    float expand = m_sidebarExpand.get();
    float sidebarW = m_sidebarWidth + (m_sidebarExpandedWidth - m_sidebarWidth) * expand;
    m_sidebar->setContentSize({sidebarW, m_height});
    m_sidebarBg->setContentSize({sidebarW, m_height});
    float shadow = m_wideSidebar ? 0.f : expand;
    m_sidebarBg->setShadow(12 * m_k * shadow, {0, 0, 0, static_cast<GLubyte>(120 * shadow)});

    int hoveredButton = interactive ? sidebarButtonAt(mouse) : -1;
    if (hoveredButton != m_hoveredSidebar) {
        if (hoveredButton >= 0) sfx::hover(sfx::sound::SIDEBAR_HOVER);
        m_hoveredSidebar = hoveredButton;
    }
    m_sidebarFadeTime += dt;
    int order = 0;
    for (size_t i = 0; i < m_sections.size(); i++) {
        auto& s = m_sections[i];
        if (!s.visible) continue;
        // SidebarIconButton.UpdateState, 500 ms: Content1 selected, else Light1
        // hovered / Light3; the hover box is Light4 at 0.1.
        float hov = int(i) == hoveredButton ? 1.f : 0.f;
        if (std::abs(s.hovered.target() - hov) > 0.01f) s.hovered.to(hov, 500, Easing::OutQuint);
        for (auto t : {&s.selected, &s.hovered, &s.indicatorHeight}) t->update(dt);
        auto colour = lerp3(lerp3(theme::rgb(theme::LIGHT3), theme::LIGHT1, s.hovered.get()), theme::CONTENT1, s.selected.get());
        // loadSidebarButtons: FadeInFromZero(500, OutQuint), 40 ms apart.
        float fade = static_cast<float>(ease(Easing::OutQuint, std::clamp((m_sidebarFadeTime * 1000.f - 40.f * order) / 500.f, 0.f, 1.f)));
        order++;
        s.sidebarIcon->setColor(colour);
        s.sidebarIcon->setOpacity(toByte(fade));
        s.sidebarLabel->setColor(colour);
        s.sidebarLabel->setOpacity(toByte(fade * expand));
        s.sidebarHover->setContentSize({sidebarW, s.sidebarHover->getContentSize().height});
        s.sidebarHover->setOpacity(toByte(0.1f * s.hovered.get() * fade));
        s.indicator->setContentSize({4 * m_k, s.indicatorHeight.get()});
        s.indicator->setOpacity(toByte(s.selected.get() * fade));
    }

    bool backHovered = interactive && overBack(mouse);
    if (backHovered && !m_backHovered) sfx::hover(sfx::sound::SIDEBAR_HOVER);
    m_backHovered = backHovered;
    auto backColour = backHovered ? theme::LIGHT1 : theme::rgb(theme::LIGHT3);
    m_backIcon->setColor(backColour);
    m_backLabel->setColor(backColour);
    m_backLabel->setOpacity(toByte(expand));
}

void SettingsOverlay::update(float dt) {
    m_slide.update(dt);

    float total = m_sidebarWidth + m_panelWidth;
    m_root->setPositionX((m_slide.get() - 1.f) * total);
    m_dim->setOpacity(toByte(DIM_ALPHA * m_slide.get()));
    if (!m_open && m_slide.get() <= 0.001f) this->setVisible(false);
    // e.g. logging in swaps "log in" for "save" / "load"; a note opening under a row.
    if (m_open && layoutChanged()) applyFilter(m_search->getString(), false);
    g_overlayOpen = m_open;
    if (!this->isVisible()) return;

    auto mouse = geode::cocos::getMousePos();
    bool interactive = m_open && m_slide.get() > 0.5f;
    float k = m_k;
    float scroll = m_scroll->scroll();
    float viewport = m_scroll->getContentSize().height;

    // The header scrolls away; the search bar follows it up, then stays
    // (SectionsContainer.UpdateAfterChildren), over a Background5 backdrop
    // whose alpha is how much of the header has gone.
    float offset = std::clamp(scroll, 0.f, m_expandableHeight);
    float barBottom = m_height + offset - m_expandableHeight - m_fixedHeight;
    m_searchBar->setPositionY(barBottom);
    float bgTop = std::min(m_height, m_height + offset);
    m_headerBg->setPositionY(barBottom);
    m_headerBg->setContentSize({m_panelWidth, std::max(0.f, bgTop - barBottom)});
    m_headerBg->setOpacity(toByte(offset / m_expandableHeight));

    // The section being read (SectionsContainer): the one clicked last until
    // the user scrolls; the first at the top, the last at the end; else the
    // last one starting above 10% down the view (past the search bar, plus a
    // little lenience).
    if (m_lastClicked >= 0 && std::abs(m_scroll->scrollTarget() - m_lastClickTarget) > 1.f) m_lastClicked = -1;
    int first = -1, last = -1;
    float smallest = FLT_MAX;
    for (size_t i = 0; i < m_sections.size(); i++) {
        if (!m_sections[i].visible) continue;
        if (first < 0) first = int(i);
        last = int(i);
        smallest = std::min(smallest, m_sections[i].bottom - m_sections[i].top);
    }
    int current = first;
    if (m_lastClicked >= 0 && m_sections[m_lastClicked].visible) {
        current = m_lastClicked;
    } else if (scroll <= 0.5f) {
        current = first;
    } else if (scroll >= m_scroll->maxScroll() - 0.5f) {
        current = last;
    } else {
        float lenience = std::min(smallest / 2, viewport * 0.05f);
        float centre = m_fixedHeight + viewport * SCROLL_Y_CENTRE + lenience;
        for (size_t i = 0; i < m_sections.size(); i++) {
            if (m_sections[i].visible && m_sections[i].top - scroll - centre <= 0) current = int(i);
        }
    }
    if (current != m_currentSection) {
        m_currentSection = current;
        for (size_t i = 0; i < m_sections.size(); i++) {
            auto& s = m_sections[i];
            bool selected = int(i) == current;
            s.selected.to(selected ? 1.f : 0.f, 500, Easing::OutQuint);
            if (selected) s.indicatorHeight.to(18 * k, 500, Easing::OutElasticHalf);
            else s.indicatorHeight.to(4 * k, 500, Easing::OutQuint);
        }
    }

    updateSidebar(dt, interactive, mouse);
    bool overSidebar = nodeContains(m_sidebar, mouse);

    // Sections other than the current one are dimmed, less while hovered.
    int hoveredSection = interactive && !overSidebar ? sectionAt(mouse) : -1;
    for (size_t i = 0; i < m_sections.size(); i++) {
        auto& s = m_sections[i];
        float target = int(i) == m_currentSection ? 0.f : int(i) == hoveredSection ? 0.5f : INACTIVE_ALPHA;
        if (std::abs(s.dimAlpha.target() - target) > 0.001f) s.dimAlpha.to(target, 300, Easing::OutQuint);
        s.dimAlpha.update(dt);
        s.dim->setOpacity(toByte(s.dimAlpha.get()));
    }

    // Row hover.
    SettingsRow* hovered = (interactive && !m_scrollDragging && !overSidebar) ? rowAt(mouse) : nullptr;
    if (m_rowDragging) hovered = m_pressedRow;
    if (hovered != m_hoveredRow) {
        if (m_hoveredRow) m_hoveredRow->setHovered(false);
        if (hovered) hovered->setHovered(true);
        m_hoveredRow = hovered;
    }
    if (hovered) hovered->hoverAt(hovered->convertToNodeSpace(mouse));
    updateTooltip(dt, m_rowDragging ? nullptr : hovered);
}

// ---------------------------------------------------------------------------
// Input

bool SettingsOverlay::ccTouchBegan(CCTouch* touch, CCEvent*) {
    if (!m_open || !this->isVisible()) return false;
    auto win = CCDirector::sharedDirector()->getWinSize();
    auto loc = touch->getLocation();

    // Toolbar stays usable, and the account / music cards over it.
    if (loc.y > win.height - m_topInset || touchOnOpenCard(loc)) return false;

    // Click outside the panel closes it, like osu!.
    float right = m_root->getPositionX() + m_sidebarWidth + m_panelWidth;
    if (loc.x > right) {
        close();
        return true;
    }

    // Let the search box take its own touches.
    if (m_search && nodeContains(m_search, loc)) return false;

    m_touchStart = m_lastTouch = loc;
    m_scrollDragging = false;
    m_rowDragging = false;
    m_dragVelocity = 0;
    m_pressedRow = nullptr;
    m_pressedSection = -1;
    m_pressedBack = overBack(loc);
    if (m_pressedBack) return true;
    m_pressedSidebar = sidebarButtonAt(loc);
    if (m_pressedSidebar < 0 && inList(loc)) {
        int section = sectionAt(loc);
        if (section >= 0 && section != m_currentSection) {
            // SettingsSection.OnClick: the first tap on a dimmed section scrolls to it.
            m_pressedSection = section;
        } else if ((m_pressedRow = rowAt(loc))) {
            auto local = m_pressedRow->convertToNodeSpace(loc);
            m_pressedRow->setPressed(true);
            // Only a slider's bar takes the touch as a drag: anywhere else on a
            // row, moving the finger scrolls the list.
            if (m_pressedRow->wantsDragAt(local)) {
                m_rowDragging = true;
                m_pressedRow->onDrag(local);
            }
        }
    }
    return true;
}

void SettingsOverlay::ccTouchMoved(CCTouch* touch, CCEvent*) {
    auto loc = touch->getLocation();
    float dy = loc.y - m_lastTouch.y;
    m_lastTouch = loc;

    if (m_rowDragging && m_pressedRow) {
        m_pressedRow->onDrag(m_pressedRow->convertToNodeSpace(loc));
        return;
    }
    if (!m_scrollDragging && m_pressedSidebar < 0 && !m_pressedBack && ccpDistance(loc, m_touchStart) > 5 * m_k
        && m_scroll->containsWorldPoint(m_touchStart)) {
        m_scrollDragging = true;
        if (m_pressedRow) m_pressedRow->setPressed(false);
        m_pressedRow = nullptr;
        m_pressedSection = -1;
        m_lastClicked = -1; // the user scrolls themselves
        m_scroll->beginDrag();
    }
    if (m_scrollDragging) {
        // Content follows the finger: dragging up scrolls down.
        m_scroll->dragBy(dy);
        float dt = CCDirector::sharedDirector()->getDeltaTime();
        if (dt > 0) m_dragVelocity = m_dragVelocity * 0.5f + (dy / dt) * 0.5f;
    }
}

void SettingsOverlay::ccTouchEnded(CCTouch* touch, CCEvent*) {
    auto loc = touch->getLocation();
    if (m_pressedBack) {
        m_pressedBack = false;
        if (overBack(loc)) {
            sfx::click(sfx::sound::SIDEBAR_SELECT);
            close();
        }
        return;
    }
    if (m_pressedRow) m_pressedRow->setPressed(false);
    if (m_rowDragging) {
        if (m_pressedRow) m_pressedRow->onDragEnd();
    } else if (m_scrollDragging) {
        m_scroll->endDrag(m_dragVelocity);
    } else if (m_pressedSidebar >= 0) {
        if (sidebarButtonAt(loc) == m_pressedSidebar) {
            sfx::click(sfx::sound::SIDEBAR_SELECT);
            scrollToSection(m_pressedSidebar);
        }
    } else if (m_pressedSection >= 0) {
        if (sectionAt(loc) == m_pressedSection) scrollToSection(m_pressedSection);
    } else if (m_pressedRow && rowAt(loc) == m_pressedRow) {
        m_pressedRow->onClick(m_pressedRow->convertToNodeSpace(loc));
    }
    m_scrollDragging = false;
    m_rowDragging = false;
    m_pressedRow = nullptr;
    m_pressedSidebar = -1;
    m_pressedSection = -1;
}

void SettingsOverlay::ccTouchCancelled(CCTouch* touch, CCEvent* e) {
    ccTouchEnded(touch, e);
}

} // namespace lazer
