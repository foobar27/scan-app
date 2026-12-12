#pragma once

#include "model/Batch.h"

#include <QAbstractListModel>
#include <QHash>
#include <QPixmap>

namespace scanapp {

class BatchListModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles {
        PageIdRole = Qt::UserRole + 1,
        ImagePathRole,
        StartsNewDocumentRole,
        DocumentIndexRole,
        PageInDocumentRole,
        DocumentPageCountRole,
        RevisionRole,
        ThumbnailRole,
    };

    explicit BatchListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

    Qt::DropActions supportedDropActions() const override;
    QStringList mimeTypes() const override;
    QMimeData* mimeData(const QModelIndexList& indexes) const override;
    bool canDropMimeData(const QMimeData* data, Qt::DropAction action,
                         int row, int column, const QModelIndex& parent) const override;
    bool dropMimeData(const QMimeData* data, Qt::DropAction action,
                      int row, int column, const QModelIndex& parent) override;

    const Batch& batch() const noexcept { return batch_; }

    int appendPage(const std::filesystem::path& imagePath, bool startsNewDocument = false);
    int insertPage(int row, const std::filesystem::path& imagePath, bool startsNewDocument = false);
    bool replacePageImage(int row, const std::filesystem::path& imagePath);
    bool bumpPageRevision(int row);
    bool removePage(int row);

    bool canSplitBefore(int row) const;
    bool canMergeWithPrevious(int row) const;
    bool splitBefore(int row);
    bool mergeWithPrevious(int row);
    bool movePage(int fromRow, int toRow);

    int findRowById(std::uint64_t id) const;
    void removePagesByIds(const std::vector<std::uint64_t>& ids);
    void clear();

signals:
    void batchChanged();
    void pageMoved(int newRow);

private:
    struct CachedThumbnail {
        int revision = -1;
        QPixmap pixmap;
    };

    QPixmap thumbnailForPage(const Page& page) const;
    void notifyAllMetadataChanged();

    Batch batch_;
    mutable QHash<quint64, CachedThumbnail> thumbnailCache_;
};

} // namespace scanapp
