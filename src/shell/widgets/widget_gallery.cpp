// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/widgets/widget_gallery.h"

#include <algorithm>
#include <cmath>

#include "base/i18n.h"
#include "shell/common/file_theme_icon.h"
#include "shell/widgets/widget_view.h"
#include "ui/application.h"
#include "ui/button.h"
#include "ui/color_provider.h"
#include "ui/event.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/theme.h"
#include "ui/window.h"

using cutefish::i18n::tr;

namespace cutefish::shell {

namespace {

using namespace widget_metrics;

constexpr double kIconSize = 26;
// Rows sit kPadding inside the gallery, so their corners stay concentric with it.
constexpr double kRowRadius = WidgetGallery::kRadius - WidgetGallery::kPadding;

class KindRow final : public ui::View
{
public:
    KindRow(WidgetKind kind, std::function<void(WidgetKind)> pick)
        : m_kind(kind)
        , m_pick(std::move(pick))
        , m_icon(addChild<FileThemeIcon>(widgetIconName(kind), kIconSize))
        , m_name(addChild<ui::Label>(widgetName(kind)))
    {
        m_name->setVerticallyCentered(true);
        m_name->setFadesWhenDisabled(false);
    }

    void setSelected(bool selected)
    {
        m_selected = selected;
        m_name->setColor(selected ? ui::ColorId::HighlightedText : ui::ColorId::Text);
        requestPaint();
    }

    void retranslate() { m_name->setText(widgetName(m_kind)); }

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const double height = geometry().height;
        m_icon->setGeometry({8, (height - kIconSize) / 2, kIconSize, kIconSize});
        m_name->setGeometry({8 + kIconSize + 10, 0, geometry().width - kIconSize - 26, height});
    }

    void paint(ui::Painter &painter) override
    {
        if (m_selected)
            painter.fillRoundedRect(localRect(), kRowRadius, ui::Theme::current().highlight);
    }

    void pointerRelease(const ui::PointerEvent &event) override
    {
        if (event.button == ui::MouseButton::Left && localRect().contains(event.position))
            m_pick(m_kind);
    }

private:
    WidgetKind m_kind;
    std::function<void(WidgetKind)> m_pick;
    FileThemeIcon *m_icon;
    ui::Label *m_name;
    bool m_selected = false;
};

// A live widget on a plate of its own shape, its size named under it.
class PreviewTile final : public ui::View
{
public:
    PreviewTile(WidgetKind kind, WidgetSize size, const WidgetData &data, std::function<void()> add)
        : m_size(size)
        , m_add(std::move(add))
        , m_caption(addChild<ui::Label>(widgetSizeName(size)))
    {
        std::unique_ptr<WidgetView> widget = createWidgetView(kind, size, data);
        m_widget = widget.get();
        addChild(std::move(widget));
        m_caption->setTextAlignment(ui::Label::TextAlignment::Center);
        m_caption->setVerticallyCentered(true);
        m_caption->setColor(ui::ColorId::DisabledText);
        m_caption->setFadesWhenDisabled(false);
        setTracksHover(true);
    }

    WidgetView *widget() const { return m_widget; }

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const base::Size size = widgetPixelSize(m_size);
        m_widget->setGeometry({0, 0, double(size.width()), double(size.height())});
        m_caption->setGeometry(
                {0, double(size.height()), double(size.width()), double(WidgetGallery::kCaptionHeight)});
    }

    void paint(ui::Painter &painter) override
    {
        const base::Size size = widgetPixelSize(m_size);
        const ui::RectF plate {0, 0, double(size.width()), double(size.height())};
        painter.fillRoundedRect(plate, kRadius, ui::color(ui::ColorId::SecondBackground));
        if (isHovered())
            painter.strokeRoundedRect(plate, kRadius, ui::Theme::current().highlight, 2);
    }

    void hoverChanged() override { requestPaint(); }

    void pointerRelease(const ui::PointerEvent &event) override
    {
        if (event.button == ui::MouseButton::Left && localRect().contains(event.position) && m_add)
            m_add();
    }

private:
    WidgetSize m_size;
    std::function<void()> m_add;
    ui::Label *m_caption;
    WidgetView *m_widget = nullptr;
};

} // namespace

WidgetGallery::WidgetGallery(const WidgetData &data)
    : m_data(data)
    , m_title(addChild<ui::Label>())
    , m_description(addChild<ui::Label>())
    , m_done(addChild<ui::Button>(tr("Done")))
{
    for (WidgetKind kind : widgetKinds())
        m_rows.push_back(addChild<KindRow>(kind, [this](WidgetKind picked) { select(picked); }));
    m_title->setFontSize(20);
    m_title->setWeight(600);
    m_title->setFadesWhenDisabled(false);
    m_description->setColor(ui::ColorId::DisabledText);
    m_description->setFadesWhenDisabled(false);
    m_done->onClicked = [this] {
        if (onDone)
            onDone();
    };
    m_languageChanged = ui::Application::instance()->languageChanged.connect([this] { retranslate(); });
    select(WidgetKind::Clock);
}

WidgetGallery::~WidgetGallery() = default;

base::Size WidgetGallery::preferredSize()
{
    int widest = 0;
    int tallest = 0;
    for (WidgetKind kind : widgetKinds()) {
        int width = 0;
        for (WidgetSize size : widgetSizes(kind)) {
            width += widgetPixelSize(size).width() + (width > 0 ? kPreviewGap : 0);
            tallest = std::max(tallest, widgetPixelSize(size).height());
        }
        widest = std::max(widest, width);
    }
    return base::Size(kPadding + kSidebarWidth + kPadding * 2 + widest + kPadding * 2,
                      kPadding + kHeaderHeight + kPadding + tallest + kCaptionHeight + kPadding * 2);
}

void WidgetGallery::select(WidgetKind kind)
{
    m_kind = kind;
    for (size_t i = 0; i < m_rows.size(); ++i)
        static_cast<KindRow *>(m_rows[i])->setSelected(widgetKinds()[i] == kind);
    m_title->setText(widgetName(kind));
    m_description->setText(widgetDescription(kind) + " " + tr("Click a size to add it to the desktop."));
    rebuildPreviews();
    if (onSelectionChanged)
        onSelectionChanged();
}

void WidgetGallery::refresh()
{
    for (ui::View *preview : m_previews)
        static_cast<PreviewTile *>(preview)->widget()->refresh();
}

void WidgetGallery::retranslate()
{
    for (ui::View *row : m_rows)
        static_cast<KindRow *>(row)->retranslate();
    m_done->setText(tr("Done"));
    select(m_kind);
}

void WidgetGallery::rebuildPreviews()
{
    for (ui::View *preview : m_previews)
        takeChild(preview);
    m_previews.clear();
    for (WidgetSize size : widgetSizes(m_kind)) {
        const WidgetKind kind = m_kind;
        m_previews.push_back(addChild<PreviewTile>(kind, size, m_data, [this, kind, size] {
            if (onAdd)
                onAdd(kind, size);
        }));
    }
    requestLayout();
    requestPaint();
}

bool WidgetGallery::keyPress(const ui::KeyEvent &event)
{
    if (event.key == ui::key::Escape || event.key == ui::key::Return || event.key == ui::key::KeypadEnter) {
        if (onDone)
            onDone();
        return true;
    }
    return false;
}

void WidgetGallery::layout()
{
    const double width = geometry().width;
    const double height = geometry().height;
    for (size_t i = 0; i < m_rows.size(); ++i) {
        m_rows[i]->setGeometry(
                {double(kPadding), double(kPadding + kRowHeight * int(i)), double(kSidebarWidth), double(kRowHeight)});
    }

    const double left = kPadding + kSidebarWidth + kPadding * 2;
    const double right = width - kPadding * 2;
    const ui::SizeF done = m_done->sizeHint();
    m_done->setGeometry({right - done.width, double(kPadding + 4), done.width, done.height});
    m_title->setGeometry({left, double(kPadding + 4), right - left - done.width - kPadding, 28});
    m_description->setGeometry({left, double(kPadding + 34), right - left, 20});

    const double top = kPadding + kHeaderHeight + kPadding;
    double x = left;
    for (ui::View *preview : m_previews) {
        const base::Size size = widgetPixelSize(static_cast<PreviewTile *>(preview)->widget()->widgetSize());
        // Each tile sits on the row's centre line.
        const double tallest = height - top - kPadding * 2 - kCaptionHeight;
        const double y = top + std::max(0.0, (tallest - size.height()) / 2);
        preview->setGeometry({x, y, double(size.width()), double(size.height() + kCaptionHeight)});
        x += size.width() + kPreviewGap;
    }
}

void WidgetGallery::paint(ui::Painter &painter)
{
    if (onPainted)
        onPainted();
    // Half a logical pixel: one device pixel, fainter below 2x.
    const double scale = window() ? window()->scale() : 1;
    const double devicePixels = std::max(1.0, std::round(0.5 * scale));
    const ui::Color separator = ui::color(ui::ColorId::HeaderSeparator);
    painter.drawVerticalLine(kPadding * 2 + kSidebarWidth, kPadding, geometry().height - kPadding * 2,
                             separator.withAlpha(separator.a / 255.0 * 0.5 * scale / devicePixels),
                             int(devicePixels));
}

} // namespace cutefish::shell
