// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_WIDGETS_WIDGET_GALLERY_H_
#define CUTEFISH_SHELL_WIDGETS_WIDGET_GALLERY_H_

#include <functional>
#include <vector>

#include "base/geometry.h"
#include "base/signal.h"
#include "shell/widgets/widget_catalog.h"
#include "ui/view.h"

namespace cutefish::ui {
class Button;
class Label;
} // namespace cutefish::ui

namespace cutefish::shell {

struct WidgetData;

// The widgets to add: the kinds down the side, the chosen one's sizes as
// live previews; a click on a preview adds it.
class WidgetGallery : public ui::View
{
public:
    static constexpr int kPadding = 16;
    static constexpr double kRadius = 26;
    static constexpr int kSidebarWidth = 200;
    static constexpr int kRowHeight = 40;
    static constexpr int kHeaderHeight = 56;
    static constexpr int kPreviewGap = 24;
    static constexpr int kCaptionHeight = 26;

    explicit WidgetGallery(const WidgetData &data);
    ~WidgetGallery() override;

    WidgetKind selectedKind() const { return m_kind; }
    void select(WidgetKind kind);
    // Reads the data again, for the previews.
    void refresh();

    // For every kind's sizes to fit beside the sidebar.
    static base::Size preferredSize();

    std::function<void(WidgetKind kind, WidgetSize size)> onAdd;
    std::function<void()> onDone;
    std::function<void()> onSelectionChanged;
    // Before each paint, so the window's glass follows the theme.
    std::function<void()> onPainted;

    bool keyPress(const ui::KeyEvent &event) override;
    bool acceptsFocus() const override { return true; }

protected:
    void layout() override;
    void paint(ui::Painter &painter) override;

private:
    void rebuildPreviews();
    void retranslate();

    const WidgetData &m_data;
    WidgetKind m_kind = WidgetKind::Clock;
    std::vector<ui::View *> m_rows;
    ui::Label *m_title;
    ui::Label *m_description;
    ui::Button *m_done;
    std::vector<ui::View *> m_previews;
    base::Subscription m_languageChanged;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_WIDGETS_WIDGET_GALLERY_H_
