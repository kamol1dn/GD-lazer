#include "SettingsRows.hpp"

#include "../../audio/Sfx.hpp"
#include "../core/Text.hpp"
#include "../core/Theme.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>

using namespace cocos2d;

namespace lazer {

namespace {
    GLubyte toByte(float a) { return static_cast<GLubyte>(std::clamp(a, 0.f, 1.f) * 255.f); }

    std::string lower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
        return s;
    }

    std::string upper(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::toupper(c); });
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

    constexpr ccColor4B HOVER_BG {255, 255, 255, 12};
}

// ---------------------------------------------------------------------------

SectionHeaderRow* SectionHeaderRow::create(std::string const& title, float width, float k) {
    auto row = new SectionHeaderRow();
    row->init();
    row->autorelease();
    // SettingsSection: the title in 30, the rows starting header_size + 6 below its top.
    row->setContentSize({width, 36 * k});
    auto text = makeText(title, Weight::Regular, 30 * k);
    text->setAnchorPoint({0, 0.5f});
    text->setPosition({0, 21 * k});
    row->addChild(text);
    row->m_searchText = lower(title);
    return row;
}

SubsectionHeaderRow* SubsectionHeaderRow::create(std::string const& title, float width, float k) {
    auto row = new SubsectionHeaderRow();
    row->init();
    row->autorelease();
    row->setContentSize({width, 36 * k});
    auto text = makeText(upper(title), Weight::Bold, 15 * k);
    text->setColor(theme::LIGHT1);
    text->setAnchorPoint({0, 0.5f});
    text->setPosition({0, 16 * k});
    row->addChild(text);
    row->m_searchText = lower(title);
    return row;
}

// ---------------------------------------------------------------------------

ToggleRow* ToggleRow::create(std::string const& label, float width, float k,
                             std::function<bool()> get, std::function<bool()> toggle) {
    return make<ToggleRow>(label, width, k, std::move(get), std::move(toggle));
}

bool ToggleRow::init(std::string const& label, float width, float k,
                     std::function<bool()> get, std::function<bool()> toggle) {
    if (!CCNode::init()) return false;
    m_get = std::move(get);
    m_toggle = std::move(toggle);
    m_searchText = lower(label);
    float h = 36 * k;
    this->setContentSize({width, h});

    m_hoverBg = RoundedBox::create({width + 12 * k, h}, 5 * k, HOVER_BG);
    m_hoverBg->setPosition({width / 2, h / 2});
    m_hoverBg->setOpacity(0);
    this->addChild(m_hoverBg);

    // Nub.cs: 50 x 15 with a 3px border (osu! px).
    m_nubWidth = 50 * k;
    m_nubHeight = 15 * k;
    m_border = 3 * k;

    auto text = makeText(label, Weight::Regular, 17 * k);
    text->setAnchorPoint({0, 0.5f});
    text->setPosition({0, h / 2});
    // Keep long GD labels clear of the switch.
    float maxTextWidth = width - m_nubWidth - 10 * k;
    if (text->getScaledContentSize().width > maxTextWidth) {
        text->setScale(text->getScale() * maxTextWidth / text->getScaledContentSize().width);
    }
    this->addChild(text, 1);

    m_nub = RoundedBox::create({m_nubWidth, m_nubHeight}, m_nubHeight / 2, {0, 0, 0, 0});
    m_nub->setAnchorPoint({1, 0.5f});
    m_nub->setPosition({width, h / 2});
    this->addChild(m_nub, 1);

    setValue(m_get ? m_get() : false, false);
    this->scheduleUpdate();
    this->update(0);
    return true;
}

void ToggleRow::setValue(bool on, bool animate) {
    // Nub.onCurrentValueChanged
    float d = animate ? 200.f : 0.f;
    m_fill.to(on ? 1.f : 0.f, d, Easing::OutQuint);
    if (on) {
        m_widthFactor.to(1.f, d, Easing::OutElasticHalf);
        m_borderScale.to(8.5f / 3.f, d, Easing::OutElasticHalf);
    } else {
        m_widthFactor.to(0.75f, d, Easing::OutQuint);
        m_borderScale.to(1.f, d, Easing::OutQuint);
    }
}

void ToggleRow::refresh() {
    setValue(m_get ? m_get() : false, false);
}

void ToggleRow::setHovered(bool hovered) {
    m_hover.to(hovered ? 1.f : 0.f, hovered ? 100.f : 300.f, Easing::OutQuint);
}

void ToggleRow::onClick(CCPoint) {
    if (!m_toggle) return;
    bool on = m_toggle();
    sfx::play(on ? sfx::sound::CHECK_ON : sfx::sound::CHECK_OFF);
    setValue(on, true);
}

void ToggleRow::update(float dt) {
    for (auto t : {&m_widthFactor, &m_fill, &m_borderScale, &m_hover}) t->update(dt);

    auto accent = theme::HIGHLIGHT1;
    float w = m_nubWidth * m_widthFactor.get();
    m_nub->setContentSize({w, m_nubHeight});
    m_nub->setRadius(m_nubHeight / 2);
    m_nub->setBorder(std::min(m_border * m_borderScale.get(), m_nubHeight / 2), accent);
    m_nub->setFillColor({accent.r, accent.g, accent.b, toByte(m_fill.get())});
    m_hoverBg->setOpacity(toByte(m_hover.get()));
}

// ---------------------------------------------------------------------------

SliderRow* SliderRow::create(std::string const& label, float width, float k,
                             std::function<float()> get, std::function<void(float)> set,
                             std::function<std::string(float)> format) {
    return make<SliderRow>(label, width, k, std::move(get), std::move(set), std::move(format));
}

bool SliderRow::init(std::string const& label, float width, float k,
                     std::function<float()> get, std::function<void(float)> set,
                     std::function<std::string(float)> format) {
    if (!CCNode::init()) return false;
    m_get = std::move(get);
    m_set = std::move(set);
    m_format = std::move(format);
    m_searchText = lower(label);
    float h = 52 * k;
    this->setContentSize({width, h});

    auto text = makeText(label, Weight::Regular, 17 * k);
    text->setAnchorPoint({0, 0.5f});
    text->setPosition({0, h - 14 * k});
    this->addChild(text);

    m_valueLabel = makeText("", Weight::SemiBold, 15 * k);
    m_valueLabel->setAnchorPoint({1, 0.5f});
    m_valueLabel->setPosition({width, h - 14 * k});
    m_valueLabel->setColor(theme::LIGHT1);
    this->addChild(m_valueLabel);

    m_barX = 0;
    m_barW = width;
    m_barY = 14 * k;
    float barH = 5 * k;
    m_track = RoundedBox::create({m_barW, barH}, barH / 2, theme::DARK3);
    m_track->setAnchorPoint({0, 0.5f});
    m_track->setPosition({m_barX, m_barY});
    this->addChild(m_track);

    m_filled = RoundedBox::create({0, barH}, barH / 2, theme::HIGHLIGHT1);
    m_filled->setAnchorPoint({0, 0.5f});
    m_filled->setPosition({m_barX, m_barY});
    this->addChild(m_filled);

    m_nub = RoundedBox::create({30 * k, 15 * k}, 7.5f * k, theme::HIGHLIGHT1);
    m_nub->setBorder(3 * k, {255, 255, 255, 255});
    this->addChild(m_nub, 1);

    refresh();
    this->scheduleUpdate();
    return true;
}

void SliderRow::refresh() {
    m_value = std::clamp(m_get ? m_get() : 0.f, 0.f, 1.f);
    layoutBar();
}

void SliderRow::layoutBar() {
    float x = m_barX + m_barW * m_value;
    m_filled->setContentSize({m_barW * m_value, m_filled->getContentSize().height});
    float nubW = m_nub->getContentSize().width;
    m_nub->setPosition({std::clamp(x, m_barX + nubW / 2, m_barX + m_barW - nubW / 2), m_barY});
    if (m_format) m_valueLabel->setString(m_format(m_value).c_str());
}

void SliderRow::onDrag(CCPoint local) {
    m_value = std::clamp((local.x - m_barX) / m_barW, 0.f, 1.f);
    if (m_set) m_set(m_value);
    layoutBar();
    playTick();
}

// OsuSliderBar.playSample: at most every 30 ms, only when the shown value
// changed, pitch rising with the value, and a low "clunk" at either end.
void SliderRow::playTick() {
    auto shown = m_format ? m_format(m_value) : std::to_string(m_value);
    double now = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (now - m_lastTickMs <= 30 || shown == m_lastTickValue) return;
    m_lastTickMs = now;
    m_lastTickValue = shown;

    float frequency = 1.f + m_value * 0.2f;
    if (m_value == 0.f || m_value == 1.f) frequency -= 0.5f;
    sfx::play(sfx::sound::NOTCH_TICK, 0.01f, frequency);
}

void SliderRow::setHovered(bool hovered) {
    m_hover.to(hovered ? 1.f : 0.f, 200, Easing::OutQuint);
}

void SliderRow::update(float dt) {
    m_hover.update(dt);
    // Nub grows slightly while hovered.
    m_nub->setScale(1.f + 0.15f * m_hover.get());
}

// ---------------------------------------------------------------------------

InfoRow* InfoRow::create(float width, float k, char const* glyph,
                         std::function<std::string()> title, std::function<std::string()> subtitle) {
    return make<InfoRow>(width, k, glyph, std::move(title), std::move(subtitle));
}

bool InfoRow::init(float width, float k, char const* glyph,
                   std::function<std::string()> title, std::function<std::string()> subtitle) {
    if (!CCNode::init()) return false;
    m_title = std::move(title);
    m_subtitle = std::move(subtitle);
    float h = 58 * k;
    this->setContentSize({width, h});

    // Avatar-style circle with the icon.
    float d = 40 * k;
    auto circle = RoundedBox::create({d, d}, d / 2, theme::DARK3);
    circle->setPosition({d / 2, h / 2});
    this->addChild(circle);
    auto icon = makeIcon(glyph, 18 * k);
    icon->setColor(theme::LIGHT1);
    icon->setPosition({d / 2, h / 2});
    this->addChild(icon, 1);

    m_titleLabel = makeText("", Weight::SemiBold, 18 * k);
    m_titleLabel->setAnchorPoint({0, 0});
    m_titleLabel->setPosition({d + 12 * k, h / 2 + 1 * k});
    this->addChild(m_titleLabel, 1);

    m_subtitleLabel = makeText("", Weight::Regular, 14 * k);
    m_subtitleLabel->setColor(theme::FOREGROUND1);
    m_subtitleLabel->setAnchorPoint({0, 1});
    m_subtitleLabel->setPosition({d + 12 * k, h / 2 - 1 * k});
    this->addChild(m_subtitleLabel, 1);

    refresh();
    this->scheduleUpdate();
    return true;
}

void InfoRow::refresh() {
    auto title = m_title ? m_title() : "";
    auto subtitle = m_subtitle ? m_subtitle() : "";
    if (title != m_lastTitle) m_titleLabel->setString((m_lastTitle = title).c_str());
    if (subtitle != m_lastSubtitle) m_subtitleLabel->setString((m_lastSubtitle = subtitle).c_str());
    m_searchText = lower(title + " " + subtitle);
}

void InfoRow::update(float) {
    // Cheap: the providers read a few fields, labels only change when the text does.
    refresh();
}

ChoiceRow* ChoiceRow::create(std::string const& label, float width, float k,
                             std::function<std::string()> value, std::function<void(int)> step) {
    return make<ChoiceRow>(label, width, k, std::move(value), std::move(step));
}

bool ChoiceRow::init(std::string const& label, float width, float k,
                     std::function<std::string()> value, std::function<void(int)> step) {
    if (!CCNode::init()) return false;
    m_value = std::move(value);
    m_step = std::move(step);
    m_searchText = lower(label);
    m_k = k;
    float h = 40 * k;
    this->setContentSize({width, h});

    m_hoverBg = RoundedBox::create({width + 12 * k, h}, 5 * k, HOVER_BG);
    m_hoverBg->setPosition({width / 2, h / 2});
    m_hoverBg->setOpacity(0);
    this->addChild(m_hoverBg);

    m_boxWidth = std::min(220 * k, width * 0.5f);
    auto text = makeText(label, Weight::Regular, 17 * k);
    text->setAnchorPoint({0, 0.5f});
    text->setPosition({0, h / 2});
    float maxTextWidth = width - m_boxWidth - 12 * k;
    if (text->getScaledContentSize().width > maxTextWidth) {
        text->setScale(text->getScale() * maxTextWidth / text->getScaledContentSize().width);
    }
    this->addChild(text, 1);

    m_box = RoundedBox::create({m_boxWidth, 30 * k}, 5 * k, theme::DARK3);
    m_box->setAnchorPoint({1, 0.5f});
    m_box->setPosition({width, h / 2});
    this->addChild(m_box, 1);
    float left = width - m_boxWidth;
    auto prev = makeIcon(icon::CHEVRON_RIGHT, 12 * k);
    prev->setScaleX(-prev->getScaleX());
    prev->setColor(theme::LIGHT1);
    prev->setPosition({left + 14 * k, h / 2});
    this->addChild(prev, 2);
    auto next = makeIcon(icon::CHEVRON_RIGHT, 12 * k);
    next->setColor(theme::LIGHT1);
    next->setPosition({width - 14 * k, h / 2});
    this->addChild(next, 2);

    m_valueLabel = makeText("", Weight::SemiBold, 16 * k);
    m_valueLabel->setPosition({left + m_boxWidth / 2, h / 2});
    this->addChild(m_valueLabel, 2);
    refresh();
    this->scheduleUpdate();
    return true;
}

void ChoiceRow::refresh() {
    auto value = m_value ? m_value() : "";
    if (value == m_last) return;
    m_last = value;
    m_valueLabel->setString(value.c_str());
    float base = m_valueLabel->getScaleY();
    m_valueLabel->setScaleX(base);
    float maxW = m_boxWidth - 44 * m_k;
    if (m_valueLabel->getScaledContentSize().width > maxW) {
        m_valueLabel->setScaleX(base * maxW / m_valueLabel->getScaledContentSize().width);
    }
}

void ChoiceRow::setHovered(bool hovered) {
    m_hover.to(hovered ? 1.f : 0.f, hovered ? 100.f : 300.f, Easing::OutQuint);
}

void ChoiceRow::onClick(CCPoint local) {
    if (!m_step) return;
    float width = this->getContentSize().width;
    float left = width - m_boxWidth;
    // The box's left half steps back; everything else steps forward.
    int dir = local.x >= left && local.x < left + m_boxWidth / 2 ? -1 : 1;
    sfx::play(sfx::sound::CHECK_ON);
    m_step(dir);
    m_flash.set(1.f);
    m_flash.to(0.f, 300, Easing::OutQuint);
    refresh();
}

void ChoiceRow::update(float dt) {
    m_hover.update(dt);
    m_flash.update(dt);
    m_hoverBg->setOpacity(toByte(m_hover.get()));
    m_box->setFillColor(theme::lerp(theme::DARK3, theme::COLOUR3, std::clamp(m_hover.get() * 0.35f + m_flash.get() * 0.65f, 0.f, 1.f)));
}

ButtonRow* ButtonRow::create(std::string const& label, float width, float k,
                             std::function<void()> action, bool dangerous) {
    return make<ButtonRow>(label, width, k, std::move(action), dangerous);
}

bool ButtonRow::init(std::string const& label, float width, float k, std::function<void()> action, bool dangerous) {
    if (!CCNode::init()) return false;
    m_action = std::move(action);
    m_searchText = lower(label);
    float h = 42 * k;
    float bh = 32 * k;
    this->setContentSize({width, h});

    // DangerousSettingsButton uses a red tone.
    m_color = dangerous ? ccColor4B{204, 51, 85, 255} : theme::COLOUR3;
    m_bg = RoundedBox::create({width, bh}, 5 * k, m_color);
    m_bg->setPosition({width / 2, h / 2});
    this->addChild(m_bg);

    auto text = makeText(label, Weight::SemiBold, 16 * k);
    text->setPosition({width / 2, h / 2});
    this->addChild(text, 1);

    this->scheduleUpdate();
    return true;
}

void ButtonRow::setHovered(bool hovered) {
    if (hovered && m_enabled) sfx::hover(sfx::sound::BUTTON_HOVER);
    m_hover.to(hovered ? 1.f : 0.f, 200, Easing::OutQuint);
}

void ButtonRow::onClick(CCPoint) {
    if (!m_enabled) return;
    sfx::click(sfx::sound::BUTTON_SELECT);
    m_flash.set(1.f);
    m_flash.to(0.f, 400, Easing::OutQuint);
    if (m_action) m_action();
}

void ButtonRow::update(float dt) {
    m_hover.update(dt);
    m_flash.update(dt);
    float t = std::clamp(m_hover.get() * 0.15f + m_flash.get() * 0.4f, 0.f, 1.f);
    auto base = m_enabled ? m_color : theme::lerp(m_color, {40, 40, 40, 255}, 0.7f);
    m_bg->setFillColor(theme::lerp(base, {255, 255, 255, 255}, m_enabled ? t : 0.f));
}

} // namespace lazer
