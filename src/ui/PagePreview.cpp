#include "ui/PagePreview.h"

#include <QPainter>
#include <QPaintEvent>

namespace scanapp {

PagePreview::PagePreview(QWidget* parent)
    : QWidget(parent) {
    setMinimumSize(360, 420);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void PagePreview::setPageImage(const QString& imagePath) {
    currentPath_ = imagePath;
    if (imagePath.isEmpty()) {
        image_ = QImage();
    } else {
        image_ = QImage(imagePath);
    }
    update();
}

void PagePreview::clear() {
    currentPath_.clear();
    image_ = QImage();
    update();
}

void PagePreview::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setRenderHint(QPainter::Antialiasing, true);

    // Subtle matte backdrop behind the page
    const QColor backdrop = palette().color(QPalette::Window).darker(108);
    painter.fillRect(rect(), backdrop);

    if (image_.isNull()) {
        painter.setPen(palette().color(QPalette::PlaceholderText));
        QFont f = font();
        f.setPointSize(f.pointSize() + 2);
        painter.setFont(f);
        painter.drawText(rect().adjusted(32, 32, -32, -32),
                         Qt::AlignCenter | Qt::TextWordWrap,
                         QStringLiteral("No page selected.\n\nClick Scan or press a button on the scanner to capture a page."));
        return;
    }

    const int margin = 20;
    const QRect avail = rect().adjusted(margin, margin, -margin, -margin);
    if (avail.width() <= 0 || avail.height() <= 0) {
        return;
    }

    const QSize targetSize = image_.size().scaled(avail.size(), Qt::KeepAspectRatio);
    const QRect target(
        avail.left() + (avail.width() - targetSize.width()) / 2,
        avail.top() + (avail.height() - targetSize.height()) / 2,
        targetSize.width(),
        targetSize.height());

    // Soft page shadow
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 35));
    painter.drawRect(target.translated(3, 4));

    painter.drawImage(target, image_);

    painter.setPen(QPen(palette().color(QPalette::Mid), 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(target);
}

} // namespace scanapp
