#include "FormRows.hpp"

#include "../../audio/Sfx.hpp"
#include "../core/Text.hpp"
#include "../core/Theme.hpp"

#include <Geode/Geode.hpp>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>

using namespace geode::prelude;

namespace lazer {

namespace {
    GLubyte toByte(float a) { return static_cast<GLubyte>(std::clamp(a, 0.f, 1.f) * 255.f); }

    std::string lower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
        return s;
    }

    template <class T, class... Args>
    T* make(Args&&... args) {
        auto ret = new T();
        if (ret->init(std::forward<Args>(args)...)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    ccColor4B rgba(ccColor3B c, GLubyte a = 255) { return {c.r, c.g, c.b, a}; }
    ccColor4B alpha(ccColor4B c, float a) { return {c.r, c.g, c.b, toByte(a)}; }
    ccColor3B lerp3(ccColor3B a, ccColor3B b, float t) { return theme::rgb(theme::lerp(rgba(a), rgba(b), t)); }

    // Color4.Lighten: multiplies by 1 + amount.
    ccColor4B lighten(ccColor4B c, float amount) {
        auto f = [amount](GLubyte v) { return static_cast<GLubyte>(std::min(255.f, v * (1 + amount))); };
        return {f(c.r), f(c.g), f(c.b), c.a};
    }

    // Opacity for a node and everything under it (plain CCNodes don't cascade).
    void setOpacityDeep(CCNode* node, GLubyte opacity) {
        if (auto rgba = typeinfo_cast<CCRGBAProtocol*>(node)) rgba->setOpacity(opacity);
        for (auto child : CCArrayExt<CCNode*>(node->getChildren())) setOpacityDeep(child, opacity);
    }

    // FormFieldCaption / FormSliderBar: Caption1 (14) and the value (16), osu! px.
    constexpr float CAPTION_SIZE = 14.f;
    constexpr float VALUE_SIZE = 16.f;
    // FormControlBackground.
    constexpr float CORNER_RADIUS = 5.f;
    constexpr float BORDER_THICKNESS = 2.5f;
    constexpr float STYLE_DURATION = 250.f;
    // SettingsRevertToDefaultButton.WIDTH, and how far it slides out (WIDTH - 10).
    constexpr float REVERT_WIDTH = 28.f;
    constexpr float REVERT_SHOWN_X = REVERT_WIDTH - 10.f;
}

// ---------------------------------------------------------------------------
// FormRow

bool FormRow::initCard(float width, float k, float cardHeight) {
    if (!CCNode::init()) return false;
    m_k = k;
    m_width = width;
    m_cardHeight = cardHeight;
    this->setContentSize({width, cardHeight});

    // Behind the card at its right edge; slides out into the panel's right padding.
    m_revert = RoundedBox::create({REVERT_WIDTH * k, cardHeight}, CORNER_RADIUS * k, theme::BACKGROUND3);
    m_revert->setAnchorPoint({0, 0});
    m_revert->setVisible(false);
    this->addChild(m_revert, 0);
    m_revertIcon = makeIcon(icon::ROTATE_LEFT, 10 * k);
    m_revertIcon->setColor(theme::LIGHT1);
    // Centred, with margins left 12 / right 5: sits in the part that sticks out.
    m_revertIcon->setPosition({(REVERT_WIDTH / 2 + (12 - 5) / 2.f) * k, cardHeight / 2});
    m_revert->addChild(m_revertIcon);

    m_card = CCNode::create();
    m_card->setContentSize({width, cardHeight});
    this->addChild(m_card, 1);

    m_bg = RoundedBox::create({width, cardHeight}, CORNER_RADIUS * k, theme::BACKGROUND4_DARK);
    m_bg->setAnchorPoint({0, 0});
    m_card->addChild(m_bg, 0);

    // Flash on commit: a vertical gradient from transparent to Dark2.
    float inset = BORDER_THICKNESS * k;
    m_flash = RoundedBox::create({width - inset * 2, cardHeight - inset * 2}, (CORNER_RADIUS - BORDER_THICKNESS) * k,
                                 alpha(theme::DARK2, 0));
    m_flash->setVerticalGradient(alpha(theme::DARK2, 0), theme::DARK2);
    m_flash->setAnchorPoint({0, 0});
    m_flash->setPosition({inset, inset});
    m_flash->setOpacity(0);
    m_card->addChild(m_flash, 0);

    this->scheduleUpdate();
    return true;
}

float FormRow::makeCaption(std::string const& text, float maxWidth, float k) {
    m_caption = makeWrappedText(text, CAPTION_SIZE * k, maxWidth, theme::CONTENT2);
    m_searchText = lower(text);
    return m_caption->getContentSize().height;
}

CCPoint FormRow::toCard(CCPoint local) const {
    return local - m_card->getPosition();
}

void FormRow::setHovered(bool hovered) {
    m_hovered = hovered;
    if (!hovered) m_overRevert = m_overCard = false;
}

void FormRow::hoverAt(CCPoint local) {
    auto p = toCard(local);
    m_overRevert = m_revertShown && p.x > m_width && p.y >= 0 && p.y <= m_cardHeight;
    m_overCard = p.x >= 0 && p.x <= m_width && p.y >= 0 && p.y <= m_cardHeight;
}

void FormRow::setFocused(bool focused) {
    m_focus.to(focused ? 1.f : 0.f, STYLE_DURATION, Easing::OutQuint);
}

void FormRow::flash() {
    m_flashAlpha.set(1.f);
    m_flashAlpha.to(0.f, 800, Easing::OutQuint);
}

bool FormRow::clickRevert(CCPoint local) {
    auto p = toCard(local);
    if (!m_revertShown || p.x <= m_width || p.y < 0 || p.y > m_cardHeight) return false;
    if (m_reset) {
        sfx::click(sfx::sound::DEFAULT_SELECT);
        m_reset();
        onReverted();
    }
    return true;
}

void FormRow::update(float dt) {
    for (auto t : {&m_hover, &m_focus, &m_flashAlpha, &m_revertX, &m_revertHover, &m_noteSize, &m_noteAlpha}) t->update(dt);
    float k = m_k;

    // FormControlBackground: Normal -> Hovered (Background5 -> Dark4, Light4
    // border) -> Focused (Background5 -> Dark3, Highlight1 border), 250 OutQuint.
    bool hovered = cardHovered();
    if (hovered != m_cardWasHovered) {
        m_cardWasHovered = hovered;
        m_hover.to(hovered ? 1.f : 0.f, STYLE_DURATION, Easing::OutQuint);
        if (hovered) sfx::hover(sfx::sound::DEFAULT_HOVER);
    }
    float h = m_hover.get(), f = m_focus.get();
    auto top = theme::lerp(theme::BACKGROUND4_DARK, theme::BACKGROUND5, std::max(h, f));
    auto bottom = theme::lerp(theme::lerp(theme::BACKGROUND4_DARK, theme::DARK4, h), theme::DARK3, f);
    m_bg->setVerticalGradient(top, bottom);
    // With no border showing, the border takes the fill's colour.
    m_bg->setBorder(BORDER_THICKNESS * k, theme::lerp(theme::lerp(theme::BACKGROUND4_DARK, theme::LIGHT4, h),
                                                     theme::HIGHLIGHT1, f));
    m_flash->setOpacity(toByte(m_flashAlpha.get()));

    // Revert to default: FadeIn + MoveToX(18, 200, OutElasticQuarter); hides
    // with MoveToX(0, 120, OutExpo).
    bool showRevert = m_isDefault && !m_isDefault();
    if (showRevert != m_revertShown) {
        m_revertShown = showRevert;
        if (showRevert) m_revertX.to(REVERT_SHOWN_X * k, 200, Easing::OutElasticQuarter);
        else m_revertX.to(0, 120, Easing::OutExpo);
    }
    m_revertHover.to(m_overRevert ? 1.f : 0.f, 300, Easing::OutQuint);
    m_revert->setVisible(m_revertShown || m_revertX.get() > 0.01f);
    m_revert->setFillColor(theme::lerp(theme::BACKGROUND3, theme::BACKGROUND2, m_revertHover.get()));
    m_revertIcon->setColor(lerp3(theme::LIGHT1, theme::CONTENT2, m_revertHover.get()));

    // FormFieldCaption's "?" after the caption when there's a hint.
    if (!m_hint && m_caption && !m_tooltip.empty() && m_caption->getChildrenCount() > 0) {
        auto last = static_cast<CCNode*>(m_caption->getChildren()->lastObject());
        m_hint = makeIcon(icon::CIRCLE_QUESTION, 10 * k);
        m_hint->setColor(theme::CONTENT2);
        auto size = last->getScaledContentSize();
        m_hint->setPosition({last->getPositionX() + size.width + 10 * k, last->getPositionY() - size.height / 2 + 1 * k});
        m_caption->addChild(m_hint);
    }

    // SettingsNote: grows in 300 OutQuint, fades in 250.
    if (!m_noteText.empty() && !m_note) {
        auto rgbaNode = CCNodeRGBA::create();
        m_note = rgbaNode;
        float pad = 8 * k;
        ccColor4B bg = theme::DARK2;
        ccColor3B fg = theme::CONTENT2;
        if (m_noteType == NoteType::Warning) { bg = theme::ORANGE1; fg = theme::rgb(theme::BACKGROUND5); }
        if (m_noteType == NoteType::Critical) { bg = theme::RED1; fg = theme::rgb(theme::BACKGROUND5); }
        auto text = makeWrappedText(m_noteText, CAPTION_SIZE * k, m_width - pad * 2, fg, Weight::SemiBold);
        m_noteHeight = text->getContentSize().height + pad * 2;
        m_note->setContentSize({m_width, m_noteHeight});
        auto box = RoundedBox::create({m_width, m_noteHeight}, CORNER_RADIUS * k, bg);
        box->setAnchorPoint({0, 0});
        m_note->addChild(box);
        text->setPosition({pad, m_noteHeight - pad});
        m_note->addChild(text, 1);
        m_note->setVisible(false);
        this->addChild(m_note, 1);
    }
    bool noteOn = m_note && (!m_noteShown || m_noteShown());
    if (noteOn != m_noteOn) {
        m_noteOn = noteOn;
        m_noteSize.to(noteOn ? 1.f : 0.f, 300, Easing::OutQuint);
        m_noteAlpha.to(noteOn ? 1.f : 0.f, 250, Easing::OutQuint);
    }

    // The row grows by the note (with SettingsSection's 4 spacing above it).
    float extra = m_note ? (4 * k + m_noteHeight) * m_noteSize.get() : 0.f;
    float rowHeight = m_cardHeight + extra;
    if (std::abs(rowHeight - this->getContentSize().height) > 0.01f) {
        this->setContentSize({m_width, rowHeight});
    }
    m_card->setPosition({0, rowHeight - m_cardHeight});
    m_revert->setPosition({m_width - REVERT_WIDTH * k + m_revertX.get(), rowHeight - m_cardHeight});
    if (m_note) {
        m_note->setPosition({0, rowHeight - m_cardHeight - 4 * k - m_noteHeight});
        m_note->setVisible(m_noteAlpha.get() > 0.001f);
        setOpacityDeep(m_note, toByte(m_noteAlpha.get()));
    }
}

// ---------------------------------------------------------------------------
// FormToggleRow

FormToggleRow* FormToggleRow::create(std::string const& label, float width, float k,
                                     std::function<bool()> get, std::function<bool()> toggle) {
    return make<FormToggleRow>(label, width, k, std::move(get), std::move(toggle));
}

bool FormToggleRow::init(std::string const& label, float width, float k,
                         std::function<bool()> get, std::function<bool()> toggle) {
    m_get = std::move(get);
    m_toggle = std::move(toggle);
    // FormCheckBox: padding 9; the caption leaves SwitchButton.WIDTH + 5 on the
    // right (and room for the "?").
    float pad = 9 * k;
    float captionH = makeCaption(label, width - pad * 2 - (56 + 5) * k - 15 * k, k);
    if (!initCard(width, k, captionH + pad * 2)) return false;
    m_caption->setPosition({pad, m_cardHeight - pad});
    m_card->addChild(m_caption, 2);

    // SwitchButton: 56 x 16, round, border 3.2.
    m_switch = RoundedBox::create({56 * k, 16 * k}, 8 * k, {0, 0, 0, 0});
    m_switch->setPosition({width - pad - 28 * k, m_cardHeight / 2});
    m_card->addChild(m_switch, 2);

    setValue(m_get ? m_get() : false, false);
    this->update(0);
    return true;
}

void FormToggleRow::setValue(bool on, bool animate) {
    m_on = on;
    // SwitchButton.updateState: 1 with OutElasticQuarter 200, 0.75 with OutExpo 120.
    if (on) m_width75.to(1.f, animate ? 200 : 0, Easing::OutElasticQuarter);
    else m_width75.to(0.75f, animate ? 120 : 0, Easing::OutExpo);
    m_onColour.to(on ? 1.f : 0.f, animate ? STYLE_DURATION : 0, Easing::OutQuint);
}

void FormToggleRow::refresh() {
    setValue(m_get ? m_get() : false, false);
}

void FormToggleRow::onReverted() {
    bool on = m_get ? m_get() : false;
    if (on != m_on) {
        setValue(on, true);
        flash();
    }
}

void FormToggleRow::hoverAt(CCPoint local) {
    FormRow::hoverAt(local);
    auto p = toCard(local);
    auto box = m_switch->boundingBox();
    m_switchHovered = !m_overRevert && box.containsPoint(p);
}

void FormToggleRow::onClick(CCPoint local) {
    if (clickRevert(local)) return;
    if (toCard(local).y < 0 || !m_toggle) return;
    bool on = m_toggle();
    sfx::play(on ? sfx::sound::CHECK_ON : sfx::sound::CHECK_OFF);
    setValue(on, true);
    flash();
}

void FormToggleRow::update(float dt) {
    FormRow::update(dt);
    if (!m_hovered) m_switchHovered = false;
    if (m_switchHovered != (m_switchHover.target() > 0.5f)) {
        m_switchHover.to(m_switchHovered ? 1.f : 0.f, STYLE_DURATION, Easing::OutQuint);
    }
    for (auto t : {&m_width75, &m_onColour, &m_switchHover}) t->update(dt);

    // Off: Light4 border, empty; hovered: Highlight1 border; on: filled with
    // the border colour, Highlight1.Darken(0.1) (Highlight1 while hovered).
    float hov = m_switchHover.get(), on = m_onColour.get();
    auto offBorder = theme::lerp(theme::LIGHT4, theme::HIGHLIGHT1, hov);
    auto onBorder = theme::lerp(theme::HIGHLIGHT1_DARK, theme::HIGHLIGHT1, hov);
    auto border = theme::lerp(offBorder, onBorder, on);
    float h = 16 * m_k;
    m_switch->setContentSize({56 * m_k * m_width75.get(), h});
    m_switch->setRadius(h / 2);
    m_switch->setBorder(3.2f * m_k, border);
    m_switch->setFillColor(alpha(border, on));
}

// ---------------------------------------------------------------------------
// FormSliderRow

FormSliderRow* FormSliderRow::create(std::string const& label, float width, float k,
                                     std::function<float()> get, std::function<void(float)> set,
                                     std::function<std::string(float)> format) {
    return make<FormSliderRow>(label, width, k, std::move(get), std::move(set), std::move(format));
}

bool FormSliderRow::init(std::string const& label, float width, float k,
                         std::function<float()> get, std::function<void(float)> set,
                         std::function<std::string(float)> format) {
    m_get = std::move(get);
    m_set = std::move(set);
    m_format = std::move(format);

    // FormSliderBar: padding vertical 5, left 9, right 5; the left half holds
    // the caption over the value (padding right 10, vertical 4, spacing 4),
    // the right half the 40-tall bar.
    float left = 9 * k, right = 5 * k;
    float inner = width - left - right;
    float captionH = makeCaption(label, inner / 2 - 10 * k - 15 * k, k);
    float valueH = VALUE_SIZE * 1.15f * k;
    float cardH = std::max(40 * k, 4 * k + captionH + 4 * k + valueH + 4 * k) + 10 * k;
    if (!initCard(width, k, cardH)) return false;

    float top = cardH - 5 * k - 4 * k;
    m_caption->setPosition({left, top});
    m_card->addChild(m_caption, 2);
    m_valueLabel = makeText("", Weight::Regular, VALUE_SIZE * k);
    m_valueLabel->setAnchorPoint({0, 1});
    m_valueLabel->setPosition({left, top - captionH - 4 * k});
    m_card->addChild(m_valueLabel, 2);

    m_barX = left + inner / 2;
    m_barW = inner / 2;
    m_barH = 40 * k;
    auto bar = RoundedBox::create({m_barW, m_barH}, CORNER_RADIUS * k, theme::BACKGROUND5);
    bar->setAnchorPoint({0, 0.5f});
    bar->setPosition({m_barX, cardH / 2});
    m_card->addChild(bar, 1);

    // Light4 up to the nub's centre; its right end hides under the nub.
    m_left = RoundedBox::create({0, m_barH}, CORNER_RADIUS * k, theme::LIGHT4);
    m_left->setCornerRadii(CORNER_RADIUS * k, 0, CORNER_RADIUS * k, 0);
    m_left->setAnchorPoint({0, 0.5f});
    m_left->setPosition({m_barX, cardH / 2});
    m_card->addChild(m_left, 2);

    // InnerSliderNub: 10 wide, the bar's height, round.
    m_nub = RoundedBox::create({10 * k, m_barH}, 5 * k, theme::HIGHLIGHT1_DARK);
    m_card->addChild(m_nub, 3);

    refresh();
    this->update(0);
    return true;
}

bool FormSliderRow::onBar(CCPoint local) const {
    auto p = toCard(local);
    float y0 = (m_cardHeight - m_barH) / 2;
    return p.x >= m_barX && p.x <= m_barX + m_barW && p.y >= y0 && p.y <= y0 + m_barH;
}

bool FormSliderRow::wantsDragAt(CCPoint local) const {
    return onBar(local);
}

void FormSliderRow::setValue(float value, bool animate) {
    m_value = std::clamp(value, 0.f, 1.f);
    // InnerSlider.UpdateValue: MoveToX(value, 250, OutElasticQuarter).
    m_nubPos.to(m_value, animate ? 250 : 0, Easing::OutElasticQuarter);
    if (m_format) m_valueLabel->setString(m_format(m_value).c_str());
    // TruncatingSpriteText: keep it inside the left half.
    float maxW = m_barX - 9 * m_k - 10 * m_k;
    float base = m_valueLabel->getScaleY();
    m_valueLabel->setScaleX(base);
    if (m_valueLabel->getScaledContentSize().width > maxW) {
        m_valueLabel->setScaleX(base * maxW / m_valueLabel->getScaledContentSize().width);
    }
}

void FormSliderRow::refresh() {
    setValue(m_get ? m_get() : 0.f, false);
}

void FormSliderRow::onReverted() {
    setValue(m_get ? m_get() : 0.f, true);
    flash();
}

void FormSliderRow::onDrag(CCPoint local) {
    m_dragging = true;
    float range = m_barW - 10 * m_k; // RangePadding = NUB_WIDTH / 2 on each side
    float v = std::clamp((toCard(local).x - m_barX - 5 * m_k) / range, 0.f, 1.f);
    if (m_set) m_set(v);
    setValue(v, true);
    playTick();
}

void FormSliderRow::onDragEnd() {
    if (!m_dragging) return;
    m_dragging = false;
    // InnerSlider.Commit -> FlashOnCommit.
    flash();
}

void FormSliderRow::onClick(CCPoint local) {
    clickRevert(local);
}

void FormSliderRow::hoverAt(CCPoint local) {
    FormRow::hoverAt(local);
    m_barHovered = onBar(local);
}

// OsuSliderBar.playSample: at most every 30 ms, only when the shown value
// changed, pitch rising with the value, and a low "clunk" at either end.
void FormSliderRow::playTick() {
    auto shown = m_format ? m_format(m_value) : std::to_string(m_value);
    double now = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (now - m_lastTickMs <= 30 || shown == m_lastTickValue) return;
    m_lastTickMs = now;
    m_lastTickValue = shown;

    float frequency = 1.f + m_value * 0.2f;
    if (m_value == 0.f || m_value == 1.f) frequency -= 0.5f;
    sfx::play(sfx::sound::NOTCH_TICK, 0.01f, frequency);
}

void FormSliderRow::update(float dt) {
    FormRow::update(dt);
    if (!m_hovered) m_barHovered = false;
    bool lit = m_barHovered || m_dragging;
    if (lit != (m_nubHover.target() > 0.5f)) m_nubHover.to(lit ? 1.f : 0.f, STYLE_DURATION, Easing::OutQuint);
    for (auto t : {&m_nubPos, &m_nubHover, &m_defaultHeight}) t->update(dt);

    float k = m_k;
    float range = m_barW - 10 * k;
    float nubX = m_barX + 5 * k + range * m_nubPos.get();
    float y = m_cardHeight / 2;
    m_nub->setPosition({nubX, y});
    m_nub->setFillColor(theme::lerp(theme::HIGHLIGHT1_DARK, theme::HIGHLIGHT1, m_nubHover.get()));
    m_left->setContentSize({std::clamp(nubX - m_barX, 0.f, m_barW), m_barH});

    // The default's marker: a 4-wide additive line, 28 tall while the value is
    // the default, else a dot (250 OutElasticQuarter).
    if (m_defaultValue >= 0) {
        if (!m_defaultLine) {
            m_defaultLine = RoundedBox::create({4 * k, 6 * k}, 2 * k, alpha(rgba(theme::CONTENT2), 0.3f));
            m_defaultLine->setAdditive(true);
            m_card->addChild(m_defaultLine, 4);
        }
        bool atDefault = !m_isDefault || m_isDefault();
        float target = (atDefault ? 28.f : 6.f) * k;
        if (std::abs(m_defaultHeight.target() - target) > 0.01f) m_defaultHeight.to(target, 250, Easing::OutElasticQuarter);
        m_defaultLine->setContentSize({4 * k, std::max(4 * k, m_defaultHeight.get())});
        m_defaultLine->setPosition({m_barX + 5 * k + range * m_defaultValue, y});
        auto colour = lerp3(theme::CONTENT2, theme::CONTENT1, m_nubHover.get());
        m_defaultLine->setFillColor(alpha(rgba(colour), 0.3f));
    }
}

// ---------------------------------------------------------------------------
// FormButtonRow

FormButtonRow* FormButtonRow::create(std::string const& label, float width, float k,
                                     std::function<void()> action, bool dangerous) {
    return make<FormButtonRow>(label, width, k, std::move(action), dangerous);
}

bool FormButtonRow::init(std::string const& label, float width, float k, std::function<void()> action, bool dangerous) {
    if (!CCNode::init()) return false;
    m_action = std::move(action);
    m_searchText = lower(label);
    float h = 40 * k;
    this->setContentSize({width, h});

    // RoundedButton: Colour3 (DangerousSettingsButtonV2: Pink3); hovering fades
    // it to Lighten(0.2).
    m_color = dangerous ? theme::PINK3 : theme::COLOUR3;
    m_lightColor = lighten(m_color, 0.2f);

    m_content = CCNode::create();
    m_content->setContentSize({width, h});
    m_content->setAnchorPoint({0.5f, 0.5f});
    m_content->setPosition({width / 2, h / 2});
    this->addChild(m_content);

    m_bg = RoundedBox::create({width, h}, 5 * k, m_color);
    m_bg->setAnchorPoint({0, 0});
    m_content->addChild(m_bg);

    // OsuButton's additive white hover and flash layers.
    m_hoverLayer = RoundedBox::create({width, h}, 5 * k, {255, 255, 255, 255});
    m_hoverLayer->setAnchorPoint({0, 0});
    m_hoverLayer->setAdditive(true);
    m_hoverLayer->setOpacity(0);
    m_content->addChild(m_hoverLayer, 1);

    auto text = makeText(label, Weight::Bold, 16 * k);
    text->setPosition({width / 2, h / 2});
    float maxW = width - 20 * k;
    if (text->getScaledContentSize().width > maxW) text->setScale(text->getScale() * maxW / text->getScaledContentSize().width);
    m_content->addChild(text, 2);

    m_flashLayer = RoundedBox::create({width, h}, 5 * k, {255, 255, 255, 128});
    m_flashLayer->setAnchorPoint({0, 0});
    m_flashLayer->setAdditive(true);
    m_flashLayer->setOpacity(0);
    m_content->addChild(m_flashLayer, 3);

    this->scheduleUpdate();
    return true;
}

void FormButtonRow::setHovered(bool hovered) {
    if (hovered == m_hovered) return;
    m_hovered = hovered;
    if (hovered) {
        sfx::hover(sfx::sound::BUTTON_HOVER);
        // OsuButton.OnHover: FadeTo(0.2, 40) then to HoverLayerFinalAlpha (0 for RoundedButton) over 800.
        m_hoverFlash.to(0.2f, 40, Easing::OutQuint);
        m_hoverFlashHold = 0.04f;
    } else {
        m_hoverFlash.to(0.f, 800, Easing::OutQuint);
        m_hoverFlashHold = 0;
    }
    m_light.to(hovered ? 1.f : 0.f, 300, Easing::OutQuint);
}

void FormButtonRow::setPressed(bool pressed) {
    // OsuButton: ScaleTo(0.9, 4000, OutQuint) while held, back with OutElastic 1000.
    if (pressed) m_scale.to(0.9f, 4000, Easing::OutQuint);
    else m_scale.to(1.f, 1000, Easing::OutElastic);
}

void FormButtonRow::onClick(CCPoint) {
    sfx::click(sfx::sound::BUTTON_SELECT);
    m_flash.set(1.f);
    m_flash.to(0.f, 500, Easing::OutQuint);
    if (m_action) m_action();
}

void FormButtonRow::update(float dt) {
    if (m_hoverFlashHold > 0) {
        m_hoverFlashHold -= dt;
        if (m_hoverFlashHold <= 0) m_hoverFlash.to(0.f, 800, Easing::OutQuint);
    }
    for (auto t : {&m_light, &m_hoverFlash, &m_flash, &m_scale}) t->update(dt);
    m_bg->setFillColor(theme::lerp(m_color, m_lightColor, m_light.get()));
    m_hoverLayer->setOpacity(toByte(m_hoverFlash.get()));
    m_flashLayer->setOpacity(toByte(m_flash.get()));
    m_content->setScale(m_scale.get());
}

// ---------------------------------------------------------------------------

FormSubsectionHeaderRow* FormSubsectionHeaderRow::create(std::string const& title, float width, float k) {
    auto row = new FormSubsectionHeaderRow();
    row->init();
    row->autorelease();
    // header_height 43, font 20, margin horizontal 5.
    row->setContentSize({width, 43 * k});
    auto text = makeText(title, Weight::Regular, 20 * k);
    text->setAnchorPoint({0, 0.5f});
    text->setPosition({5 * k, 21.5f * k});
    row->addChild(text);
    row->m_searchText = lower(title);
    return row;
}

} // namespace lazer
