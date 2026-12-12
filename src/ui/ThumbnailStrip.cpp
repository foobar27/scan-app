#include "ui/ThumbnailStrip.h"

#include "model/BatchListModel.h"

#include <QPainter>
#include <QStyledItemDelegate>

namespace scanapp {

namespace {

constexpr int kHeaderHeight = 30;
constexpr int kCardPadding = 8;
constexpr int kThumbHeight = 200;
constexpr int kFooterHeight = 22;
constexpr int kItemWidth = 212;

class ThumbnailDelegate : public QStyledItemDelegate {
public:
    explicit ThumbnailDelegate(QObject* parent = nullptr)
        : QStyledItemDelegate(parent) {}

    QSize sizeHint(const QStyleOptionViewItem& /*option*/, const QModelIndex& index) const override {
        const bool isDocStart = index.data(BatchListModel::StartsNewDocumentRole).toBool();
        const int h = (isDocStart ? kHeaderHeight + 6 : 0) + kCardPadding * 2 + kThumbHeight + kFooterHeight + 8;
        return QSize(kItemWidth, h);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const QPalette& pal = option.palette;
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const bool isDocStart = index.data(BatchListModel::StartsNewDocumentRole).toBool();
        const int docIndex = index.data(BatchListModel::DocumentIndexRole).toInt();
        const int pageInDoc = index.data(BatchListModel::PageInDocumentRole).toInt();
        const int docPageCount = index.data(BatchListModel::DocumentPageCountRole).toInt();
        const QPixmap thumb = index.data(BatchListModel::ThumbnailRole).value<QPixmap>();

        QRect r = option.rect.adjusted(6, 4, -6, -4);

        if (isDocStart) {
            QRect headerRect(r.left(), r.top(), r.width(), kHeaderHeight);
            QColor headerBg = pal.color(QPalette::Highlight);
            headerBg.setAlpha(selected ? 55 : 35);
            painter->setPen(Qt::NoPen);
            painter->setBrush(headerBg);
            painter->drawRoundedRect(headerRect, 6, 6);

            QFont headerFont = option.font;
            headerFont.setBold(true);
            painter->setFont(headerFont);
            painter->setPen(pal.color(QPalette::Text));
            const QString headerText = QStringLiteral("Document %1 (%2 %3)")
                                           .arg(docIndex + 1)
                                           .arg(docPageCount)
                                           .arg(docPageCount == 1 ? QStringLiteral("page") : QStringLiteral("pages"));
            painter->drawText(headerRect.adjusted(10, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft, headerText);

            r.setTop(headerRect.bottom() + 6);
        }

        // Card background & selection border
        QColor cardBg = pal.color(QPalette::Base);
        QColor borderColor = selected ? pal.color(QPalette::Highlight) : pal.color(QPalette::Mid);
        painter->setBrush(cardBg);
        painter->setPen(QPen(borderColor, selected ? 2.5 : 1.0));
        painter->drawRoundedRect(r, 6, 6);

        // Thumbnail image centered in the card
        QRect thumbRect(r.left() + kCardPadding,
                        r.top() + kCardPadding,
                        r.width() - 2 * kCardPadding,
                        kThumbHeight);

        if (!thumb.isNull()) {
            const QSize scaledSize = thumb.size().scaled(thumbRect.size(), Qt::KeepAspectRatio);
            const QRect target(
                thumbRect.left() + (thumbRect.width() - scaledSize.width()) / 2,
                thumbRect.top() + (thumbRect.height() - scaledSize.height()) / 2,
                scaledSize.width(),
                scaledSize.height());
            painter->drawPixmap(target, thumb);
            painter->setPen(QPen(pal.color(QPalette::Mid), 1));
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(target);
        } else {
            painter->setPen(pal.color(QPalette::PlaceholderText));
            painter->drawText(thumbRect, Qt::AlignCenter, QStringLiteral("No preview"));
        }

        // Footer caption
        QRect footerRect(r.left() + kCardPadding,
                         thumbRect.bottom() + 4,
                         r.width() - 2 * kCardPadding,
                         kFooterHeight);
        painter->setFont(option.font);
        painter->setPen(selected ? pal.color(QPalette::Highlight) : pal.color(QPalette::Text));
        painter->drawText(footerRect, Qt::AlignCenter, QStringLiteral("Page %1").arg(pageInDoc + 1));

        painter->restore();
    }
};

} // namespace

ThumbnailStrip::ThumbnailStrip(QWidget* parent)
    : QListView(parent) {
    setItemDelegate(new ThumbnailDelegate(this));
    setSelectionMode(QAbstractItemView::SingleSelection);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDropIndicatorShown(true);
    setDragDropMode(QAbstractItemView::InternalMove);
    setDefaultDropAction(Qt::MoveAction);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setUniformItemSizes(false);
    setSpacing(2);
    setMinimumWidth(228);

    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const QModelIndex idx = indexAt(pos);
        if (idx.isValid()) {
            setCurrentIndex(idx);
            emit contextMenuRequestedForRow(idx.row(), viewport()->mapToGlobal(pos));
        }
    });
}

int ThumbnailStrip::selectedRow() const {
    const QModelIndex idx = currentIndex();
    return idx.isValid() ? idx.row() : -1;
}

void ThumbnailStrip::selectRow(int row) {
    if (!model() || row < 0 || row >= model()->rowCount()) {
        clearSelection();
        setCurrentIndex(QModelIndex());
        return;
    }
    const QModelIndex idx = model()->index(row, 0);
    setCurrentIndex(idx);
    scrollTo(idx, QAbstractItemView::EnsureVisible);
}

} // namespace scanapp
