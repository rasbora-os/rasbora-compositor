// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <algorithm>
#include <filesystem>

#include "base/i18n.h"
#include "shell/widgets/photo_library.h"
#include "shell/widgets/widget_view.h"
#include "ui/label.h"
#include "ui/painter.h"

using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace cutefish::shell {

namespace {

using namespace widget_metrics;

class PhotoWidget final : public WidgetView
{
public:
    PhotoWidget(WidgetSize size, const WidgetData &data)
        : WidgetView(WidgetKind::Photos, size, data)
        , m_title(addText(13, 600, ui::ColorId::Text))
        , m_hint(addText(11, 400, ui::ColorId::DisabledText))
    {
        m_title->setText(tr("No Photos"));
        m_title->setTextAlignment(ui::Label::TextAlignment::Center);
        m_hint->setTextAlignment(ui::Label::TextAlignment::Center);
        m_hint->setWrap(true);
        refresh();
    }

    void refresh() override
    {
        const PhotoLibrary *photos = data().photos;
        const bool empty = photos && photos->isScanned() && photos->image().isNull();
        m_title->setVisible(empty);
        m_hint->setVisible(empty);
        if (empty) {
            const std::string folder = std::filesystem::path(photos->folder()).filename().string();
            m_hint->setText(format(tr("Add pictures to {folder} to see them here."), {{"folder", folder}}));
        }
        requestPaint();
    }

protected:
    void layout() override
    {
        const ui::RectF content = contentRect();
        const double middle = content.y + content.height / 2;
        m_title->setGeometry({content.x, middle - 20, content.width, 18});
        m_hint->setGeometry({content.x, middle + 2, content.width, 32});
    }

    void paint(ui::Painter &painter) override
    {
        const PhotoLibrary *photos = data().photos;
        if (!photos || photos->image().isNull())
            return;
        const ui::Image &image = photos->image();
        const ui::RectF bounds = localRect();
        // Cover: the picture fills the widget, its overflow cut off around the centre.
        const double scale = std::max(bounds.width / image.width(), bounds.height / image.height());
        const double width = image.width() * scale;
        const double height = image.height() * scale;
        painter.save();
        painter.clipRoundedRect(bounds, kRadius);
        painter.drawImage(image, {bounds.x + (bounds.width - width) / 2, bounds.y + (bounds.height - height) / 2,
                                  width, height});
        painter.restore();
    }

private:
    ui::Label *m_title;
    ui::Label *m_hint;
};

} // namespace

std::unique_ptr<WidgetView> createPhotoWidget(WidgetSize size, const WidgetData &data)
{
    return std::make_unique<PhotoWidget>(size, data);
}

} // namespace cutefish::shell
