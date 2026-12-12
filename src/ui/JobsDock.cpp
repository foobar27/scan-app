#include "ui/JobsDock.h"

#include "jobs/JobList.h"

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <filesystem>

namespace scanapp {

namespace {
QString stageLabel(JobStage stage) {
    switch (stage) {
    case JobStage::WaitingForOcr:
        return QStringLiteral("Waiting for OCR");
    case JobStage::BuildingPdfa:
        return QStringLiteral("Building PDF/A");
    case JobStage::Uploading:
        return QStringLiteral("Uploading");
    case JobStage::Succeeded:
        return QStringLiteral("Uploaded");
    case JobStage::Failed:
        return QStringLiteral("Failed");
    }
    return {};
}
} // namespace

JobsDock::JobsDock(JobList* jobList, QWidget* parent)
    : QDockWidget(QStringLiteral("Background Jobs"), parent)
    , jobList_(jobList)
    , listWidget_(new QListWidget(this)) {
    setObjectName(QStringLiteral("JobsDock"));
    setAllowedAreas(Qt::BottomDockWidgetArea | Qt::RightDockWidgetArea);

    listWidget_->setSelectionMode(QAbstractItemView::NoSelection);
    listWidget_->setSpacing(4);
    setWidget(listWidget_);

    if (jobList_) {
        connect(jobList_, &JobList::jobsChanged, this, &JobsDock::rebuildList);
    }
    rebuildList();
}

void JobsDock::rebuildList() {
    listWidget_->clear();
    if (!jobList_) {
        return;
    }

    const auto& jobs = jobList_->jobs();
    if (jobs.empty()) {
        auto* emptyItem = new QListWidgetItem(QStringLiteral("No submitted jobs yet."), listWidget_);
        emptyItem->setFlags(Qt::NoItemFlags);
        return;
    }

    // Show newest jobs at the top.
    for (auto it = jobs.rbegin(); it != jobs.rend(); ++it) {
        const DocumentJob& job = *it;

        auto* rowWidget = new QWidget(listWidget_);
        auto* hLayout = new QHBoxLayout(rowWidget);
        hLayout->setContentsMargins(8, 6, 8, 6);

        auto* textLayout = new QVBoxLayout();
        textLayout->setSpacing(2);

        std::error_code existsEc;
        const bool pdfExists = !job.outputPdfPath.empty()
                               && std::filesystem::is_regular_file(job.outputPdfPath, existsEc);
        const QString pdfPath = QString::fromStdString(job.outputPdfPath.string());

        auto* titleLabel = new QLabel(rowWidget);
        titleLabel->setTextFormat(Qt::RichText);
        titleLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
        titleLabel->setOpenExternalLinks(false);
        if (pdfExists) {
            titleLabel->setText(QStringLiteral("<a href=\"file\"><b>%1</b></a> — %2")
                                    .arg(job.filename.toHtmlEscaped(), stageLabel(job.stage)));
            titleLabel->setToolTip(pdfPath);
            connect(titleLabel, &QLabel::linkActivated, this, [this, pdfPath](const QString&) {
                openLocalPdf(pdfPath);
            });
        } else {
            titleLabel->setText(QStringLiteral("<b>%1</b> — %2")
                                    .arg(job.filename.toHtmlEscaped(), stageLabel(job.stage)));
        }
        auto* detailLabel = new QLabel(job.statusDetail, rowWidget);
        detailLabel->setWordWrap(true);
        QFont smallFont = detailLabel->font();
        smallFont.setPointSize(std::max(8, smallFont.pointSize() - 1));
        detailLabel->setFont(smallFont);

        textLayout->addWidget(titleLabel);
        textLayout->addWidget(detailLabel);
        hLayout->addLayout(textLayout, 1);

        if (job.stage == JobStage::Failed) {
            const std::uint64_t jobId = job.id;
            const QString filename = job.filename;
            const QString location = job.outputPdfPath.empty()
                                         ? QString()
                                         : QString::fromStdString(job.outputPdfPath.parent_path().string());

            if (job.canRetry) {
                auto* retryBtn = new QPushButton(QStringLiteral("Retry"), rowWidget);
                connect(retryBtn, &QPushButton::clicked, this, [this, jobId]() {
                    if (jobList_) {
                        jobList_->retryJob(jobId);
                    }
                });
                hLayout->addWidget(retryBtn, 0, Qt::AlignVCenter);
            }

            auto* deleteBtn = new QPushButton(QStringLiteral("Delete"), rowWidget);
            connect(deleteBtn, &QPushButton::clicked, this, [this, jobId, filename, location]() {
                confirmDeleteFailedJob(jobId, filename, location);
            });
            hLayout->addWidget(deleteBtn, 0, Qt::AlignVCenter);
        }

        auto* item = new QListWidgetItem(listWidget_);
        item->setSizeHint(rowWidget->sizeHint());
        listWidget_->addItem(item);
        listWidget_->setItemWidget(item, rowWidget);
    }
}

void JobsDock::openLocalPdf(const QString& path) {
    std::error_code ec;
    if (path.isEmpty() || !std::filesystem::is_regular_file(path.toStdString(), ec)) {
        showStatus(QStringLiteral("PDF file missing: %1").arg(path));
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
        showStatus(QStringLiteral("Could not open %1").arg(path));
    }
}

void JobsDock::confirmDeleteFailedJob(std::uint64_t jobId, const QString& filename, const QString& location) {
    const QString text = location.isEmpty()
                             ? QStringLiteral("Permanently delete “%1” from the jobs list?").arg(filename)
                             : QStringLiteral("Permanently delete “%1” from “%2”?").arg(filename, location);

    QMessageBox box(this);
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(QStringLiteral("Delete failed job"));
    box.setText(text);
    box.setInformativeText(QStringLiteral("This cannot be undone."));
    box.setStandardButtons(QMessageBox::Cancel);
    QPushButton* deleteButton = box.addButton(QStringLiteral("Delete"), QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() != deleteButton || !jobList_) {
        return;
    }
    jobList_->deleteFailedJob(jobId);
}

void JobsDock::showStatus(const QString& message) {
    if (auto* mw = qobject_cast<QMainWindow*>(window())) {
        mw->statusBar()->showMessage(message, 6000);
    }
}

} // namespace scanapp
