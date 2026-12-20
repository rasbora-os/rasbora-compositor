// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/quicksearch/resume_choice_view.h"

#include <algorithm>

#include "base/i18n.h"
#include "shell/common/file_theme_icon.h"
#include "shell/quicksearch/quick_search_view.h"
#include "ui/check_box.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/theme.h"

using cutefish::i18n::tr;

namespace cutefish::shell {

// Between a row's icon and its title.
static constexpr int kGap = 10;

class ResumeChoiceRow : public ui::View
{
public:
    ResumeChoiceRow(ResumeChoiceView *choice, int index)
        : m_choice(choice)
        , m_index(index)
        , m_icon(addChild<FileThemeIcon>(std::string(), QuickSearchView::kIconSize))
        , m_title(addChild<ui::Label>())
    {
        m_title->setVerticallyCentered(true);
        m_title->setElide(ui::Label::Elide::Right);
        m_title->setFadesWhenDisabled(false);
        setTracksHover(true);
    }

    void set(const std::string &title, const std::string &icon)
    {
        m_icon->setIconName(icon);
        m_title->setText(title);
        const ui::Theme &theme = ui::Theme::current();
        m_title->setFontSize(theme.fontSize() * 1.1);
        m_title->setFontFamily(theme.fontFamily);
        requestLayout();
    }

    void setSelected(bool selected)
    {
        m_selected = selected;
        m_title->setColor(selected ? ui::ColorId::HighlightedText : ui::ColorId::Text);
        requestPaint();
    }

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const double size = QuickSearchView::kIconSize;
        const double inset = QuickSearchView::kRowRadius;
        const double height = geometry().height;
        m_icon->setGeometry({inset, (height - size) / 2, size, size});
        const double textLeft = inset + size + kGap;
        m_title->setGeometry({textLeft, 0, std::max(0.0, geometry().width - textLeft - inset), height});
    }

    void paint(ui::Painter &painter) override
    {
        if (m_selected) {
            painter.drawRoundedRect(localRect(), {QuickSearchView::kRowRadius, 0, ui::themeCorners()},
                                    ui::Theme::current().highlight);
        }
    }

    void pointerEnter() override { m_choice->select(m_index); }

    void pointerPress(const ui::PointerEvent &event) override
    {
        m_pressed = event.button == ui::MouseButton::Left;
    }

    void pointerRelease(const ui::PointerEvent &event) override
    {
        const bool clicked = m_pressed && localRect().contains(event.position);
        m_pressed = false;
        if (clicked)
            m_choice->choose(m_index);
    }

private:
    ResumeChoiceView *m_choice;
    int m_index;
    FileThemeIcon *m_icon;
    ui::Label *m_title;
    bool m_selected = false;
    bool m_pressed = false;
};

ResumeChoiceView::ResumeChoiceView()
    : m_heading(addChild<ui::Label>())
    , m_rows {addChild<ResumeChoiceRow>(this, 0), addChild<ResumeChoiceRow>(this, 1)}
    , m_remember(addChild<ui::CheckBox>())
{
    m_heading->setVerticallyCentered(true);
    m_heading->setFadesWhenDisabled(false);
    m_heading->setColor(ui::ColorId::DisabledText);
}

ResumeChoiceView::~ResumeChoiceView() = default;

void ResumeChoiceView::ask(const std::string &appName, const std::string &appIcon)
{
    const ui::Theme &theme = ui::Theme::current();
    m_heading->setText(tr("Open the conversation in"));
    m_heading->setFontSize(theme.fontSize());
    m_heading->setFontFamily(theme.fontFamily);
    m_rows[0]->set(appName, appIcon);
    m_rows[1]->set(tr("Terminal"), "utilities-terminal");
    m_remember->setText(tr("Remember my choice"));
    m_remember->setChecked(false);
    m_current = -1;
    select(0);
    requestLayout();
}

void ResumeChoiceView::select(int index)
{
    m_current = std::clamp(index, 0, int(m_rows.size()) - 1);
    for (int row = 0; row < int(m_rows.size()); ++row)
        m_rows[size_t(row)]->setSelected(row == m_current);
}

void ResumeChoiceView::choose(int index)
{
    select(index);
    if (onChosen)
        onChosen(m_current == 0 ? ResumeTarget::App : ResumeTarget::Terminal, remembers());
}

bool ResumeChoiceView::remembers() const
{
    return m_remember->isChecked();
}

bool ResumeChoiceView::handleKey(const ui::KeyEvent &event)
{
    switch (event.key) {
    case ui::key::Up:
        select(m_current - 1);
        return true;
    case ui::key::Down:
        select(m_current + 1);
        return true;
    case ui::key::Space:
        m_remember->setChecked(!m_remember->isChecked());
        return true;
    case ui::key::Return:
    case ui::key::KeypadEnter:
        choose(m_current);
        return true;
    default:
        return false;
    }
}

void ResumeChoiceView::layout()
{
    const double width = geometry().width;
    const double row = QuickSearchView::kRowHeight;
    const double inset = QuickSearchView::kRowRadius;
    m_heading->setGeometry({inset, 0, width - 2 * inset, row});
    for (size_t index = 0; index < m_rows.size(); ++index)
        m_rows[index]->setGeometry({0, row * double(index + 1), width, row});
    const double boxHeight = m_remember->sizeHint().height;
    m_remember->setGeometry({inset, row * 3 + (row - boxHeight) / 2, width - 2 * inset, boxHeight});
}

} // namespace cutefish::shell
