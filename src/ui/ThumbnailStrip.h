#pragma once

#include <QListView>

namespace scanapp {

class ThumbnailStrip : public QListView {
    Q_OBJECT

public:
    explicit ThumbnailStrip(QWidget* parent = nullptr);

    int selectedRow() const;
    void selectRow(int row);

signals:
    void contextMenuRequestedForRow(int row, const QPoint& globalPos);
};

} // namespace scanapp
