// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_QUICKSEARCH_QUICK_SEARCH_VIEW_H_
#define CUTEFISH_SHELL_QUICKSEARCH_QUICK_SEARCH_VIEW_H_

#include <functional>
#include <string>
#include <vector>

#include "base/signal.h"
#include "shell/quicksearch/quick_search_model.h"
#include "ui/text_field.h"
#include "ui/view.h"

namespace cutefish::ui {
class Icon;
class Label;
class ListView;
} // namespace cutefish::ui

namespace cutefish::shell {

// The view's keys go to onKey before the field edits with them.
class QuickSearchField : public ui::TextField
{
public:
    std::function<bool(const ui::KeyEvent &event)> onKey;

protected:
    bool keyPress(const ui::KeyEvent &event) override;
};

// A search field that grows a list of results below it as the query finds
// some.
class QuickSearchView : public ui::View
{
public:
    static constexpr int kWidth = 680;
    static constexpr int kPadding = 12;
    static constexpr double kCardRadius = 18;
    static constexpr double kRowRadius = kCardRadius - kPadding;
    static constexpr int kHeaderHeight = 44;
    static constexpr int kSearchIconSize = 22;
    static constexpr int kRowHeight = 44;
    static constexpr int kIconSize = 28;
    static constexpr int kMaxVisibleRows = 8;

    explicit QuickSearchView(QuickSearchModel &model);
    ~QuickSearchView() override;

    // As the search opens: an empty query, and the pointer has to move
    // before it selects.
    void reset();

    // The window's height for what the view shows now.
    int preferredHeight() const;

    int currentIndex() const { return m_currentIndex; }
    // Clamped to the rows, and scrolled into sight.
    void select(int index);

    QuickSearchField *field() const { return m_field; }
    ui::ListView *list() const { return m_list; }
    ui::Label *emptyLabel() const { return m_empty; }

    std::function<void()> onCloseRequested;
    std::function<void(int row)> onActivated;
    // When preferredHeight() changes.
    std::function<void()> onHeightChanged;
    // Before each paint, so the window's glass follows the theme.
    std::function<void()> onPainted;

    bool pointerMoved(ui::PointF windowPosition);
    void rowClicked(int row);

protected:
    void layout() override;
    void paint(ui::Painter &painter) override;

private:
    bool handleKey(const ui::KeyEvent &event);
    void modelChanged();
    void retranslate();
    void updateFonts();
    int visibleRows() const;

    QuickSearchModel &m_model;
    // What the selection and the rows were last shown for.
    std::string m_shownQuery;
    QuickSearchResult m_selected;
    ui::Icon *m_searchIcon;
    QuickSearchField *m_field;
    ui::ListView *m_list;
    ui::Label *m_empty;
    int m_currentIndex = 0;
    int m_height = 0;
    // Where the pointer last was, in window coordinates; none since opening.
    bool m_pointerKnown = false;
    ui::PointF m_lastPointer;
    std::vector<base::Subscription> m_subscriptions;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_QUICKSEARCH_QUICK_SEARCH_VIEW_H_
