#pragma once

#include <QDockWidget>
#include <QString>

#include <cstdint>

class QListWidget;

namespace scanapp {

class JobList;

class JobsDock : public QDockWidget {
    Q_OBJECT

public:
    explicit JobsDock(JobList* jobList, QWidget* parent = nullptr);

private slots:
    void rebuildList();

private:
    void openLocalPdf(const QString& path);
    void confirmDeleteFailedJob(std::uint64_t jobId, const QString& filename, const QString& location);
    void showStatus(const QString& message);

    JobList* jobList_ = nullptr;
    QListWidget* listWidget_ = nullptr;
};

} // namespace scanapp
