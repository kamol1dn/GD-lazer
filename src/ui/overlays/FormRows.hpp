#pragma once

#include "SettingsRows.hpp"

namespace lazer {

// The settings overlay's rows, as osu!'s current settings draw them: every
// setting is a rounded card (osu.Game/Graphics/UserInterfaceV2/FormControlBackground.cs)
// with a small caption, a revert-to-default button that slides out on its
// right while the value isn't the default (SettingsRevertToDefaultButton.cs),
// and an optional note under it (SettingsNote.cs). The other overlays keep the
// plain rows in SettingsRows.hpp.
class FormRow : public SettingsRow {
public:
    void setHovered(bool hovered) override;
    void hoverAt(cocos2d::CCPoint local) override;
    void update(float dt) override;

protected:
    bool initCard(float width, float k, float cardHeight);
    // The caption (FormFieldCaption): 14 regular in Content2, wrapped to
    // `maxWidth`. Kept in m_caption: the subclass adds it to the card (its
    // origin is the block's top-left corner) once it knows the card's height.
    float makeCaption(std::string const& text, float maxWidth, float k);
    // Local row point -> card point.
    cocos2d::CCPoint toCard(cocos2d::CCPoint local) const;
    // FormControlBackground.FlashOnCommit.
    void flash();
    // True if `local` hit the revert button (and it reverted).
    bool clickRevert(cocos2d::CCPoint local);
    // After a revert: show the new value.
    virtual void onReverted() { refresh(); }
    // Hover style of the card (FormControlBackground.VisualStyle.Hovered).
    virtual bool cardHovered() const { return m_hovered && m_overCard; }
    void setFocused(bool focused);

    float m_k = 1;
    float m_width = 0;
    float m_cardHeight = 0;
    // Card-sized holder for the control's content (origin at the card's bottom left).
    cocos2d::CCNode* m_card = nullptr;
    RoundedBox* m_bg = nullptr;
    RoundedBox* m_flash = nullptr;
    RoundedBox* m_revert = nullptr;
    cocos2d::CCLabelBMFont* m_revertIcon = nullptr;
    cocos2d::CCNode* m_caption = nullptr;
    cocos2d::CCLabelBMFont* m_hint = nullptr;
    cocos2d::CCNode* m_note = nullptr;
    float m_noteHeight = 0;
    bool m_hovered = false;
    bool m_overRevert = false;
    bool m_overCard = false;
    bool m_cardWasHovered = false;
    bool m_revertShown = false;
    bool m_noteOn = false;
    Tweened<float> m_hover {0.f};
    Tweened<float> m_focus {0.f};
    Tweened<float> m_flashAlpha {0.f};
    Tweened<float> m_revertX {0.f};
    Tweened<float> m_revertHover {0.f};
    Tweened<float> m_noteSize {0.f};
    Tweened<float> m_noteAlpha {0.f};
};

// FormCheckBox: caption on the left, osu!'s SwitchButton on the right; a click
// anywhere on the card toggles it.
class FormToggleRow : public FormRow {
public:
    static FormToggleRow* create(std::string const& label, float width, float k,
                                 std::function<bool()> get, std::function<bool()> toggle);
    void onClick(cocos2d::CCPoint local) override;
    void hoverAt(cocos2d::CCPoint local) override;
    void refresh() override;
    void update(float dt) override;

    // Public so the shared create() helper can call it.
    bool init(std::string const& label, float width, float k,
              std::function<bool()> get, std::function<bool()> toggle);

protected:
    void onReverted() override;
    void setValue(bool on, bool animate);

    std::function<bool()> m_get;
    std::function<bool()> m_toggle;
    RoundedBox* m_switch = nullptr;
    bool m_on = false;
    bool m_switchHovered = false;
    Tweened<float> m_width75 {0.75f};
    Tweened<float> m_onColour {0.f};
    Tweened<float> m_switchHover {0.f};
};

// FormSliderBar: caption and value on the left half, the bar on the right
// half. Only a touch on the bar drags it, so the list still scrolls when a
// finger lands elsewhere on the card.
class FormSliderRow : public FormRow {
public:
    static FormSliderRow* create(std::string const& label, float width, float k,
                                 std::function<float()> get, std::function<void(float)> set,
                                 std::function<std::string(float)> format);
    // The default's position on the bar (0..1): osu! marks it with a line.
    void setDefaultPosition(float value) { m_defaultValue = value; }

    bool wantsDrag() const override { return true; }
    bool wantsDragAt(cocos2d::CCPoint local) const override;
    void onDrag(cocos2d::CCPoint local) override;
    void onDragEnd() override;
    void onClick(cocos2d::CCPoint local) override;
    void hoverAt(cocos2d::CCPoint local) override;
    void refresh() override;
    void update(float dt) override;

    // Public so the shared create() helper can call it.
    bool init(std::string const& label, float width, float k,
              std::function<float()> get, std::function<void(float)> set,
              std::function<std::string(float)> format);

protected:
    bool cardHovered() const override { return FormRow::cardHovered() || m_dragging; }
    void onReverted() override;
    void setValue(float value, bool animate);
    void playTick();
    bool onBar(cocos2d::CCPoint local) const;

    std::function<float()> m_get;
    std::function<void(float)> m_set;
    std::function<std::string(float)> m_format;
    float m_value = 0;
    float m_defaultValue = -1;
    float m_barX = 0, m_barW = 0, m_barH = 0;
    bool m_dragging = false;
    bool m_barHovered = false;
    cocos2d::CCLabelBMFont* m_valueLabel = nullptr;
    RoundedBox* m_left = nullptr;
    RoundedBox* m_nub = nullptr;
    RoundedBox* m_defaultLine = nullptr;
    Tweened<float> m_nubPos {0.f};
    Tweened<float> m_nubHover {0.f};
    Tweened<float> m_defaultHeight {6.f};
    double m_lastTickMs = -1000;
    std::string m_lastTickValue;
};

// SettingsButtonV2: a full-width RoundedButton (OsuButton.cs: 40 tall,
// Colour3, lighter while hovered, shrinks while held).
class FormButtonRow : public SettingsRow {
public:
    static FormButtonRow* create(std::string const& label, float width, float k,
                                 std::function<void()> action, bool dangerous = false);
    void setHovered(bool hovered) override;
    void setPressed(bool pressed) override;
    void onClick(cocos2d::CCPoint local) override;
    void update(float dt) override;

    // Public so the shared create() helper can call it.
    bool init(std::string const& label, float width, float k, std::function<void()> action, bool dangerous);

protected:
    std::function<void()> m_action;
    cocos2d::CCNode* m_content = nullptr;
    RoundedBox* m_bg = nullptr;
    RoundedBox* m_hoverLayer = nullptr;
    RoundedBox* m_flashLayer = nullptr;
    cocos2d::ccColor4B m_color {};
    cocos2d::ccColor4B m_lightColor {};
    Tweened<float> m_light {0.f};
    Tweened<float> m_hoverFlash {0.f};
    Tweened<float> m_flash {0.f};
    Tweened<float> m_scale {1.f};
    bool m_hovered = false;
    float m_hoverFlashHold = 0;
};

// SettingsSubsection's header: 20 regular, 43 tall.
class FormSubsectionHeaderRow : public SettingsRow {
public:
    static FormSubsectionHeaderRow* create(std::string const& title, float width, float k);
    Kind kind() const override { return Kind::SubsectionHeader; }
};

} // namespace lazer
