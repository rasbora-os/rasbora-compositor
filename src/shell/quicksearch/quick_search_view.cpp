// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/quicksearch/quick_search_view.h"

#include <algorithm>
#include <cmath>

#include "base/i18n.h"
#include "shell/common/file_theme_icon.h"
#include "shell/quicksearch/resume_choice_view.h"
#include "ui/application.h"
#include "ui/color_provider.h"
#include "ui/icon.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/list_view.h"
#include "ui/painter.h"
#include "ui/theme.h"
#include "ui/window.h"

using cutefish::i18n::tr;

namespace cutefish::shell {

// Between the search glyph and the text, and between a row's icon and title.
static constexpr int kGap = 10;
// The gap between a row's title and its subtitle.
static constexpr int kSubtitleGap = 16;

bool QuickSearchField::keyPress(const ui::KeyEvent &event)
{
    if (onKey && onKey(event))
        return true;
    return ui::TextField::keyPress(event);
}

namespace {

class ResultRow : public ui::View
{
public:
    explicit ResultRow(QuickSearchView *search)
        : m_search(search)
        , m_icon(addChild<FileThemeIcon>(std::string(), QuickSearchView::kIconSize))
        , m_title(addChild<ui::Label>())
        , m_subtitle(addChild<ui::Label>())
    {
        for (ui::Label *label : {m_title, m_subtitle}) {
            label->setVerticallyCentered(true);
            label->setElide(ui::Label::Elide::Right);
            label->setFadesWhenDisabled(false);
        }
        m_subtitle->setTextAlignment(ui::Label::TextAlignment::Right);
        setTracksHover(true);
    }

    void bind(const QuickSearchResult &result, int row, bool selected)
    {
        m_row = row;
        m_selected = selected;
        m_icon->setIconName(result.iconName);
        m_title->setText(result.title);
        m_subtitle->setText(result.subtitle);
        const ui::Theme &theme = ui::Theme::current();
        m_title->setFontSize(theme.fontSize() * 1.1);
        m_title->setFontFamily(theme.fontFamily);
        m_title->setColor(selected ? ui::ColorId::HighlightedText : ui::ColorId::Text);
        m_subtitle->setFontSize(theme.fontSize());
        m_subtitle->setFontFamily(theme.fontFamily);
        m_subtitle->setColor(selected ? ui::ColorId::HighlightedText : ui::ColorId::DisabledText);
        requestLayout();
        requestPaint();
    }

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const double size = QuickSearchView::kIconSize;
        const double inset = QuickSearchView::kRowRadius;
        const double width = geometry().width;
        const double height = geometry().height;
        m_icon->setGeometry({inset, (height - size) / 2, size, size});
        const double textLeft = inset + size + kGap;
        const double textRight = width - inset - QuickSearchView::kPadding;
        const double subtitleWidth = std::min(m_subtitle->sizeHint().width, (textRight - textLeft) / 2);
        m_subtitle->setGeometry({textRight - subtitleWidth, 0, subtitleWidth, height});
        const double titleRight = subtitleWidth > 0 ? textRight - subtitleWidth - kSubtitleGap : textRight;
        m_title->setGeometry({textLeft, 0, std::max(0.0, titleRight - textLeft), height});
    }

    void paint(ui::Painter &painter) override
    {
        if (m_selected) {
            painter.drawRoundedRect(localRect(), {QuickSearchView::kRowRadius, 0, ui::themeCorners()},
                                    ui::Theme::current().highlight);
        }
    }

    void hoverMove(const ui::PointerEvent &event) override
    {
        if (m_search->pointerMoved(mapToWindow(event.position)))
            m_search->select(m_row);
    }

    void pointerPress(const ui::PointerEvent &event) override
    {
        m_pressed = event.button == ui::MouseButton::Left;
    }

    void pointerRelease(const ui::PointerEvent &event) override
    {
        const bool clicked = m_pressed && localRect().contains(event.position);
        m_pressed = false;
        if (clicked)
            m_search->rowClicked(m_row);
    }

private:
    QuickSearchView *m_search;
    FileThemeIcon *m_icon;
    ui::Label *m_title;
    ui::Label *m_subtitle;
    int m_row = -1;
    bool m_selected = false;
    bool m_pressed = false;
};

} // namespace

QuickSearchView::QuickSearchView(QuickSearchModel &model)
    : m_model(model)
    , m_searchIcon(addChild<ui::Icon>("search", kSearchIconSize))
    , m_field(addChild<QuickSearchField>())
    , m_list(addChild<ui::ListView>())
    , m_empty(addChild<ui::Label>())
    , m_choice(addChild<ResumeChoiceView>())
{
    m_searchIcon->setColor(ui::ColorId::DisabledText);

    m_field->setFrameVisible(false);
    m_field->setTextMargins(0, 0);
    m_field->setPlaceholder(tr("Quick Search"));
    m_field->onKey = [this](const ui::KeyEvent &event) { return handleKey(event); };
    m_field->onTextChanged = [this] { m_model.setQuery(m_field->text()); };

    m_list->setClipsChildren(true);
    m_list->setElastic(false);
    m_list->setVerticalBarPolicy(ui::ScrollView::BarPolicy::AlwaysOff);
    m_list->setRowHeight(kRowHeight);
    m_list->createItem = [this] { return std::make_unique<ResultRow>(this); };
    m_list->bindItem = [this](ui::View *item, size_t row) {
        static_cast<ResultRow *>(item)->bind(m_model.results()[row], int(row), int(row) == m_currentIndex);
    };

    m_empty->setTextAlignment(ui::Label::TextAlignment::Center);
    m_empty->setVerticallyCentered(true);
    m_empty->setFadesWhenDisabled(false);
    m_empty->setColor(ui::ColorId::DisabledText);
    m_empty->setText(tr("No Results"));

    m_choice->setVisible(false);
    m_choice->onChosen = [this](ResumeTarget target, bool remember) {
        if (onResumeChosen)
            onResumeChosen(target, remember);
    };

    m_subscriptions.push_back(m_model.changed.connect([this] { modelChanged(); }));
    m_subscriptions.push_back(ui::Application::instance()->languageChanged.connect([this] { retranslate(); }));
    updateFonts();
    modelChanged();
}

QuickSearchView::~QuickSearchView() = default;

void QuickSearchView::retranslate()
{
    m_field->setPlaceholder(tr("Quick Search"));
    m_empty->setText(tr("No Results"));
}

void QuickSearchView::updateFonts()
{
    const ui::Theme &theme = ui::Theme::current();
    m_field->setFontSize(theme.fontSize() * 1.6);
    m_field->setFontFamily(theme.fontFamily);
    m_empty->setFontSize(theme.fontSize() * 1.1);
    m_empty->setFontFamily(theme.fontFamily);
}

void QuickSearchView::reset()
{
    stopAsking();
    updateFonts();
    if (!m_field->text().empty())
        m_field->setText({});
    m_model.setQuery({});
    m_currentIndex = 0;
    m_pointerKnown = false;
    m_list->setScrollPosition({0, 0});
    modelChanged();
    m_field->setFocus();
    requestLayout();
}

void QuickSearchView::askResumeTarget(const std::string &appName, const std::string &appIcon)
{
    m_asking = true;
    m_choice->ask(appName, appIcon);
    m_choice->setVisible(true);
    m_list->setVisible(false);
    m_empty->setVisible(false);
    heightMayHaveChanged();
    requestLayout();
    requestPaint();
}

void QuickSearchView::stopAsking()
{
    if (!m_asking)
        return;
    m_asking = false;
    m_choice->setVisible(false);
    modelChanged();
}

int QuickSearchView::visibleRows() const
{
    if (m_asking)
        return ResumeChoiceView::kRows;
    if (m_model.query().empty())
        return 0;
    return std::clamp(m_model.count(), 1, kMaxVisibleRows);
}

int QuickSearchView::preferredHeight() const
{
    const int rows = visibleRows();
    if (rows == 0)
        return kPadding + kHeaderHeight + kPadding;
    return kPadding + kHeaderHeight + 1 + kPadding + rows * kRowHeight + kPadding;
}

void QuickSearchView::select(int index)
{
    const int count = m_model.count();
    if (count == 0)
        return;
    const int clamped = std::clamp(index, 0, count - 1);
    m_selected = m_model.results()[size_t(clamped)];
    if (clamped != m_currentIndex) {
        m_currentIndex = clamped;
        m_list->reload();
    }
    m_list->scrollToRow(size_t(clamped));
}

bool QuickSearchView::pointerMoved(ui::PointF windowPosition)
{
    if (!m_pointerKnown) {
        m_pointerKnown = true;
        m_lastPointer = windowPosition;
        return false;
    }
    if (windowPosition.x == m_lastPointer.x && windowPosition.y == m_lastPointer.y)
        return false;
    m_lastPointer = windowPosition;
    return true;
}

void QuickSearchView::rowClicked(int row)
{
    if (onActivated)
        onActivated(row, false);
}

bool QuickSearchView::handleKey(const ui::KeyEvent &event)
{
    if (m_asking) {
        if (event.key == ui::key::Escape)
            stopAsking();
        else
            m_choice->handleKey(event);
        // The query stays as it was while the choice is open.
        return true;
    }
    switch (event.key) {
    case ui::key::Escape:
        if (!m_field->text().empty())
            m_field->setText({});
        else if (onCloseRequested)
            onCloseRequested();
        return true;
    case ui::key::Up:
        select(m_currentIndex - 1);
        return true;
    case ui::key::Down:
        select(m_currentIndex + 1);
        return true;
    case ui::key::PageUp:
        select(m_currentIndex - kMaxVisibleRows);
        return true;
    case ui::key::PageDown:
        select(m_currentIndex + kMaxVisibleRows);
        return true;
    case ui::key::Return:
    case ui::key::KeypadEnter:
        if (m_model.count() > 0 && onActivated)
            onActivated(m_currentIndex, (event.modifiers & ui::ShiftModifier) != 0);
        return true;
    default:
        return false;
    }
}

// A new query starts at the top; results that change under the same query,
// as when the Settings pages arrive, keep the one the user picked.
void QuickSearchView::modelChanged()
{
    const std::vector<QuickSearchResult> &results = m_model.results();
    int current = 0;
    if (m_model.query() == m_shownQuery) {
        const auto same = std::find_if(results.begin(), results.end(), [this](const QuickSearchResult &result) {
            return result.kind == m_selected.kind && result.target == m_selected.target;
        });
        current = same != results.end() ? int(same - results.begin())
                                        : std::clamp(m_currentIndex, 0, std::max(0, int(results.size()) - 1));
    } else {
        m_shownQuery = m_model.query();
        m_list->setScrollPosition({0, 0});
    }
    m_currentIndex = current;
    m_selected = results.empty() ? QuickSearchResult() : results[size_t(current)];
    m_list->setRowCount(size_t(m_model.count()));
    m_list->reload();
    const bool searching = !m_model.query().empty() && !m_asking;
    m_list->setVisible(searching && m_model.count() > 0);
    if (!results.empty())
        m_list->scrollToRow(size_t(m_currentIndex));
    m_empty->setVisible(searching && m_model.count() == 0);
    heightMayHaveChanged();
    requestLayout();
    requestPaint();
}

void QuickSearchView::heightMayHaveChanged()
{
    const int height = preferredHeight();
    if (height != m_height) {
        m_height = height;
        if (onHeightChanged)
            onHeightChanged();
    }
}

void QuickSearchView::layout()
{
    const double width = geometry().width;
    // The glyph centred over the rows' icons, the text in line with their titles.
    const double iconX = kPadding + kRowRadius;
    m_searchIcon->setGeometry({iconX + (kIconSize - kSearchIconSize) / 2.0,
                               kPadding + (kHeaderHeight - kSearchIconSize) / 2.0, double(kSearchIconSize),
                               double(kSearchIconSize)});
    const double fieldX = iconX + kIconSize + kGap;
    m_field->setGeometry({fieldX, double(kPadding), width - fieldX - kPadding, double(kHeaderHeight)});

    const double bodyY = kPadding + kHeaderHeight + 1 + kPadding;
    const double bodyHeight = double(visibleRows() * kRowHeight);
    const ui::RectF body {double(kPadding), bodyY, width - 2 * kPadding, bodyHeight};
    m_list->setGeometry(body);
    m_empty->setGeometry(body);
    m_choice->setGeometry(body);
}

void QuickSearchView::paint(ui::Painter &painter)
{
    if (onPainted)
        onPainted();
    if (visibleRows() == 0)
        return;
    // Half a logical pixel: one device pixel, fainter below 2x.
    const double scale = window() ? window()->scale() : 1;
    const double devicePixels = std::max(1.0, std::round(0.5 * scale));
    const ui::Color separator = ui::color(ui::ColorId::HeaderSeparator);
    painter.drawHorizontalLine(kPadding, kPadding + kHeaderHeight, geometry().width - 2 * kPadding,
                               separator.withAlpha(separator.a / 255.0 * 0.5 * scale / devicePixels),
                               int(devicePixels));
}

} // namespace cutefish::shell
