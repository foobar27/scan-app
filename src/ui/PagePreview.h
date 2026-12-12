#pragma once

#include <QImage>
#include <QString>
#include <QWidget>

namespace scanapp {

class PagePreview : public QWidget {
    Q_OBJECT

public:
    explicit PagePreview(QWidget* parent = nullptr);

    void setPageImage(const QString& imagePath);
    void clear();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString currentPath_;
    QImage image_;
};

} // namespace scanapp
