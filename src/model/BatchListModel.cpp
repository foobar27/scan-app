#include "model/BatchListModel.h"

#include <QDataStream>
#include <QImage>
#include <QIODevice>
#include <QMimeData>
#include <QString>

#include <algorithm>

namespace scanapp {

namespace {
constexpr const char* kMimeType = "application/x-scan-app-page-row";
constexpr QSize kThumbnailSize(168, 232);
} // namespace

BatchListModel::BatchListModel(QObject* parent)
    : QAbstractListModel(parent) {}

int BatchListModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(batch_.size());
}

QVariant BatchListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= rowCount()) {
        return {};
    }

    const auto row = static_cast<std::size_t>(index.row());
    const Page& page = batch_.at(row);

    switch (role) {
    case Qt::DisplayRole:
        return QStringLiteral("Page %1").arg(batch_.pageIndexInDocument(row) + 1);
    case PageIdRole:
        return QVariant::fromValue<quint64>(page.id);
    case ImagePathRole:
        return QString::fromStdString(page.imagePath.string());
    case StartsNewDocumentRole:
        return (row == 0) || page.startsNewDocument;
    case DocumentIndexRole:
        return batch_.documentIndexForPage(row);
    case PageInDocumentRole:
        return batch_.pageIndexInDocument(row);
    case DocumentPageCountRole:
        return batch_.documentPageCountForPage(row);
    case RevisionRole:
        return page.revision;
    case ThumbnailRole:
        return thumbnailForPage(page);
    default:
        return {};
    }
}

Qt::ItemFlags BatchListModel::flags(const QModelIndex& index) const {
    Qt::ItemFlags defaultFlags = QAbstractListModel::flags(index);
    if (index.isValid()) {
        return defaultFlags | Qt::ItemIsDragEnabled;
    }
    return defaultFlags | Qt::ItemIsDropEnabled;
}

Qt::DropActions BatchListModel::supportedDropActions() const {
    return Qt::MoveAction;
}

QStringList BatchListModel::mimeTypes() const {
    return {QString::fromLatin1(kMimeType)};
}

QMimeData* BatchListModel::mimeData(const QModelIndexList& indexes) const {
    auto* mime = new QMimeData();
    QByteArray encoded;
    QDataStream stream(&encoded, QIODevice::WriteOnly);
    for (const QModelIndex& idx : indexes) {
        if (idx.isValid()) {
            stream << idx.row();
            break;
        }
    }
    mime->setData(QString::fromLatin1(kMimeType), encoded);
    return mime;
}

bool BatchListModel::canDropMimeData(const QMimeData* data, Qt::DropAction action,
                                     int /*row*/, int /*column*/, const QModelIndex& /*parent*/) const {
    if (action != Qt::MoveAction || !data || !data->hasFormat(QString::fromLatin1(kMimeType))) {
        return false;
    }
    return true;
}

bool BatchListModel::dropMimeData(const QMimeData* data, Qt::DropAction action,
                                  int row, int column, const QModelIndex& parent) {
    if (!canDropMimeData(data, action, row, column, parent)) {
        return false;
    }

    QByteArray encoded = data->data(QString::fromLatin1(kMimeType));
    QDataStream stream(&encoded, QIODevice::ReadOnly);
    int fromRow = -1;
    stream >> fromRow;

    if (fromRow < 0 || fromRow >= rowCount()) {
        return false;
    }

    int insertRow = row;
    if (insertRow < 0) {
        insertRow = parent.isValid() ? parent.row() : rowCount();
    }

    int toRow = (fromRow < insertRow) ? (insertRow - 1) : insertRow;
    toRow = std::clamp(toRow, 0, rowCount() - 1);

    if (toRow == fromRow) {
        return false;
    }

    if (movePage(fromRow, toRow)) {
        emit pageMoved(toRow);
        return true;
    }
    return false;
}

int BatchListModel::appendPage(const std::filesystem::path& imagePath, bool startsNewDocument) {
    return insertPage(rowCount(), imagePath, startsNewDocument);
}

int BatchListModel::insertPage(int row, const std::filesystem::path& imagePath, bool startsNewDocument) {
    const int clamped = std::clamp(row, 0, rowCount());
    beginInsertRows(QModelIndex(), clamped, clamped);
    const std::size_t inserted = batch_.insertPage(static_cast<std::size_t>(clamped), imagePath, startsNewDocument);
    endInsertRows();
    notifyAllMetadataChanged();
    emit batchChanged();
    return static_cast<int>(inserted);
}

bool BatchListModel::replacePageImage(int row, const std::filesystem::path& imagePath) {
    if (row < 0 || row >= rowCount()) {
        return false;
    }
    const auto id = batch_.at(static_cast<std::size_t>(row)).id;
    if (!batch_.replacePageImage(static_cast<std::size_t>(row), imagePath)) {
        return false;
    }
    thumbnailCache_.remove(id);
    const QModelIndex idx = index(row, 0);
    emit dataChanged(idx, idx, {ImagePathRole, RevisionRole, ThumbnailRole});
    emit batchChanged();
    return true;
}

bool BatchListModel::bumpPageRevision(int row) {
    if (row < 0 || row >= rowCount()) {
        return false;
    }
    const auto id = batch_.at(static_cast<std::size_t>(row)).id;
    if (!batch_.bumpRevision(static_cast<std::size_t>(row))) {
        return false;
    }
    thumbnailCache_.remove(id);
    const QModelIndex idx = index(row, 0);
    emit dataChanged(idx, idx, {RevisionRole, ThumbnailRole});
    emit batchChanged();
    return true;
}

bool BatchListModel::removePage(int row) {
    if (row < 0 || row >= rowCount()) {
        return false;
    }
    const auto id = batch_.at(static_cast<std::size_t>(row)).id;
    beginRemoveRows(QModelIndex(), row, row);
    const bool ok = batch_.removePage(static_cast<std::size_t>(row));
    endRemoveRows();
    if (ok) {
        thumbnailCache_.remove(id);
        notifyAllMetadataChanged();
        emit batchChanged();
    }
    return ok;
}

bool BatchListModel::canSplitBefore(int row) const {
    return row >= 0 && batch_.canSplitBefore(static_cast<std::size_t>(row));
}

bool BatchListModel::canMergeWithPrevious(int row) const {
    return row >= 0 && batch_.canMergeWithPrevious(static_cast<std::size_t>(row));
}

bool BatchListModel::splitBefore(int row) {
    if (row < 0 || !batch_.splitBefore(static_cast<std::size_t>(row))) {
        return false;
    }
    notifyAllMetadataChanged();
    emit batchChanged();
    return true;
}

bool BatchListModel::mergeWithPrevious(int row) {
    if (row < 0 || !batch_.mergeWithPrevious(static_cast<std::size_t>(row))) {
        return false;
    }
    notifyAllMetadataChanged();
    emit batchChanged();
    return true;
}

bool BatchListModel::movePage(int fromRow, int toRow) {
    if (fromRow < 0 || toRow < 0 || fromRow >= rowCount() || toRow >= rowCount() || fromRow == toRow) {
        return false;
    }
    beginResetModel();
    const bool ok = batch_.movePage(static_cast<std::size_t>(fromRow), static_cast<std::size_t>(toRow));
    endResetModel();
    if (ok) {
        emit batchChanged();
    }
    return ok;
}

int BatchListModel::findRowById(std::uint64_t id) const {
    auto found = batch_.findById(id);
    return found ? static_cast<int>(*found) : -1;
}

void BatchListModel::removePagesByIds(const std::vector<std::uint64_t>& ids) {
    if (ids.empty()) {
        return;
    }
    beginResetModel();
    batch_.removePagesByIds(ids);
    for (std::uint64_t id : ids) {
        thumbnailCache_.remove(id);
    }
    endResetModel();
    emit batchChanged();
}

void BatchListModel::clear() {
    beginResetModel();
    batch_.clear();
    thumbnailCache_.clear();
    endResetModel();
    emit batchChanged();
}

QPixmap BatchListModel::thumbnailForPage(const Page& page) const {
    auto it = thumbnailCache_.constFind(page.id);
    if (it != thumbnailCache_.constEnd() && it->revision == page.revision) {
        return it->pixmap;
    }

    QImage img(QString::fromStdString(page.imagePath.string()));
    QPixmap pixmap;
    if (!img.isNull()) {
        pixmap = QPixmap::fromImage(img.scaled(kThumbnailSize, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    thumbnailCache_.insert(page.id, CachedThumbnail{page.revision, pixmap});
    return pixmap;
}

void BatchListModel::notifyAllMetadataChanged() {
    if (rowCount() > 0) {
        emit dataChanged(index(0, 0), index(rowCount() - 1, 0),
                         {Qt::DisplayRole, StartsNewDocumentRole, DocumentIndexRole,
                          PageInDocumentRole, DocumentPageCountRole});
    }
}

} // namespace scanapp
