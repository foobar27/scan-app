#include "ui/MainWindow.h"

#include "jobs/JobList.h"
#include "ocr/OcrService.h"
#include "pdf/PdfaPipeline.h"
#include "ui/JobsDock.h"
#include "ui/PagePreview.h"
#include "ui/ThumbnailStrip.h"

#include <QAction>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QSplitter>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QTransform>
#include <QVBoxLayout>
#include <QWidget>

namespace scanapp {

MainWindow::MainWindow(ScannerBackend* scanner,
                       OcrService* ocrService,
                       PdfaPipeline* pdfaPipeline,
                       JobList* jobList,
                       std::filesystem::path sessionDir,
                       QWidget* parent)
    : QMainWindow(parent)
    , scanner_(scanner)
    , ocrService_(ocrService)
    , pdfaPipeline_(pdfaPipeline)
    , jobList_(jobList)
    , sessionDir_(std::move(sessionDir))
    , model_(new BatchListModel(this)) {
    std::error_code ec;
    std::filesystem::create_directories(sessionDir_, ec);

    setWindowTitle(QStringLiteral("Scan App"));
    resize(1160, 780);

    setupActions();
    setupUi();

    connect(model_, &BatchListModel::batchChanged, this, &MainWindow::onBatchChanged);
    connect(model_, &BatchListModel::pageMoved, this, &MainWindow::onPageMoved);
    connect(strip_->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &MainWindow::onSelectionChanged);
    connect(strip_, &ThumbnailStrip::contextMenuRequestedForRow,
            this, &MainWindow::onContextMenuRequested);

    connect(scanner_, &ScannerBackend::scanStarted, this, &MainWindow::onScanStarted);
    connect(scanner_, &ScannerBackend::scanProgress, this, &MainWindow::onScanProgress);
    connect(scanner_, &ScannerBackend::pageScanned, this, &MainWindow::onPageScanned);
    connect(scanner_, &ScannerBackend::scanFailed, this, &MainWindow::onScanFailed);
    connect(scanner_, &ScannerBackend::devicesRefreshed, this, &MainWindow::onDevicesRefreshed);
    connect(scanner_, &ScannerBackend::statusMessage, this, &MainWindow::onBackendStatus);

    if (ocrService_) {
        connect(ocrService_, &OcrService::activeCountChanged, this, [this](int, int) {
            updateJobsIndicator();
        });
        connect(ocrService_, &OcrService::pageOcrFailed, this,
                [this](quint64 pageId, int, const QString& err) {
                    statusBar()->showMessage(
                        QStringLiteral("OCR failed for page #%1: %2").arg(pageId).arg(err), 6000);
                });
    }
    if (pdfaPipeline_) {
        connect(pdfaPipeline_, &PdfaPipeline::queueStateChanged, this, [this](int, int) {
            updateJobsIndicator();
        });
    }
    if (jobList_) {
        connect(jobList_, &JobList::jobsChanged, this, [this]() {
            updateJobsIndicator();
            updateActionStates();
        });
        connect(jobList_, &JobList::documentPdfaReady, this,
                [this](quint64, const std::vector<std::uint64_t>& pageIds) {
                    model_->removePagesByIds(pageIds);
                    if (model_->rowCount() > 0 && strip_->selectedRow() < 0) {
                        strip_->selectRow(0);
                    }
                    updateActionStates();
                    updatePreview();
                    updateJobsIndicator();
                });
    }

    updateScannerStatusLabel();
    updateJobsIndicator();
    updateActionStates();
    updatePreview();
}

void MainWindow::presentWindow() {
    if (isHidden()) {
        show();
    }
    if (isMinimized()) {
        showNormal();
    }
    raise();
    activateWindow();
}

void MainWindow::requestAppendScan(bool startsNewDocument) {
    QueuedScan req;
    req.settings = currentScanSettings();
    req.mode = ScanTargetMode::Append;
    req.startsNewDocument = startsNewDocument && !model_->batch().empty();
    enqueueScan(req);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (allowClose_) {
        event->accept();
        return;
    }
    event->ignore();
    hide();
}

void MainWindow::setupActions() {
    scanAction_ = new QAction(QStringLiteral("Scan"), this);
    scanAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return));
    scanAction_->setToolTip(QStringLiteral("Scan a new page (Ctrl+Return)"));
    connect(scanAction_, &QAction::triggered, this, &MainWindow::onScanClicked);

    submitDocAction_ = new QAction(QStringLiteral("Submit Document"), this);
    submitDocAction_->setEnabled(false);
    submitDocAction_->setToolTip(QStringLiteral("Build PDF/A-2b and upload the selected document via WebDAV"));
    connect(submitDocAction_, &QAction::triggered, this, &MainWindow::onSubmitDocumentClicked);

    submitAllAction_ = new QAction(QStringLiteral("Submit All"), this);
    submitAllAction_->setEnabled(false);
    submitAllAction_->setToolTip(QStringLiteral("Build PDF/A-2b and upload every document group via WebDAV"));
    connect(submitAllAction_, &QAction::triggered, this, &MainWindow::onSubmitAllClicked);

    refreshAction_ = new QAction(QStringLiteral("Refresh Scanner"), this);
    refreshAction_->setToolTip(QStringLiteral("Discover SANE scanners and update cached device"));
    connect(refreshAction_, &QAction::triggered, this, &MainWindow::onRefreshScannerClicked);

    splitAction_ = new QAction(QStringLiteral("Split Before Page"), this);
    splitAction_->setToolTip(QStringLiteral("Start a new document at the selected page"));
    connect(splitAction_, &QAction::triggered, this, &MainWindow::onSplitOrMergeClicked);

    mergeAction_ = new QAction(QStringLiteral("Merge With Previous"), this);
    mergeAction_->setToolTip(QStringLiteral("Merge the selected page's document with the previous document"));
    connect(mergeAction_, &QAction::triggered, this, &MainWindow::onSplitOrMergeClicked);

    rotateLeftAction_ = new QAction(QStringLiteral("Rotate Left"), this);
    rotateLeftAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketLeft));
    rotateLeftAction_->setToolTip(QStringLiteral("Rotate 90° counter-clockwise (Ctrl+[)"));
    connect(rotateLeftAction_, &QAction::triggered, this, &MainWindow::onRotateLeft);

    rotateRightAction_ = new QAction(QStringLiteral("Rotate Right"), this);
    rotateRightAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketRight));
    rotateRightAction_->setToolTip(QStringLiteral("Rotate 90° clockwise (Ctrl+])"));
    connect(rotateRightAction_, &QAction::triggered, this, &MainWindow::onRotateRight);

    rotate180Action_ = new QAction(QStringLiteral("Rotate 180°"), this);
    rotate180Action_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R));
    rotate180Action_->setToolTip(QStringLiteral("Rotate 180° (Ctrl+Shift+R)"));
    connect(rotate180Action_, &QAction::triggered, this, &MainWindow::onRotate180);

    replaceAction_ = new QAction(QStringLiteral("Replace / Rescan"), this);
    replaceAction_->setToolTip(QStringLiteral("Rescan and replace the selected page in-place"));
    connect(replaceAction_, &QAction::triggered, this, &MainWindow::onReplacePage);

    insertBeforeAction_ = new QAction(QStringLiteral("Insert Before"), this);
    insertBeforeAction_->setToolTip(QStringLiteral("Scan a new page before the selected page"));
    connect(insertBeforeAction_, &QAction::triggered, this, &MainWindow::onInsertBefore);

    insertAfterAction_ = new QAction(QStringLiteral("Insert After"), this);
    insertAfterAction_->setToolTip(QStringLiteral("Scan a new page after the selected page"));
    connect(insertAfterAction_, &QAction::triggered, this, &MainWindow::onInsertAfter);

    deleteAction_ = new QAction(QStringLiteral("Delete"), this);
    deleteAction_->setShortcut(QKeySequence::Delete);
    deleteAction_->setToolTip(QStringLiteral("Delete the selected page (Del)"));
    connect(deleteAction_, &QAction::triggered, this, &MainWindow::onDeletePage);

    addAction(scanAction_);
    addAction(rotateLeftAction_);
    addAction(rotateRightAction_);
    addAction(rotate180Action_);
    addAction(deleteAction_);
}

void MainWindow::setupUi() {
    auto* mainToolbar = addToolBar(QStringLiteral("Main"));
    mainToolbar->setMovable(false);
    mainToolbar->addAction(scanAction_);

    mainToolbar->addSeparator();

    colorCombo_ = new QComboBox(this);
    colorCombo_->addItem(QStringLiteral("Color"), static_cast<int>(ColorMode::Color));
    colorCombo_->addItem(QStringLiteral("Grayscale"), static_cast<int>(ColorMode::Grayscale));
    colorCombo_->setCurrentIndex(0);
    colorCombo_->setToolTip(QStringLiteral("Scan color mode (default: Color)"));
    mainToolbar->addWidget(colorCombo_);

    dpiCombo_ = new QComboBox(this);
    dpiCombo_->addItem(QStringLiteral("300 DPI"), 300);
    dpiCombo_->addItem(QStringLiteral("600 DPI"), 600);
    dpiCombo_->setCurrentIndex(0);
    dpiCombo_->setToolTip(QStringLiteral("Scan resolution (default: 300 DPI)"));
    mainToolbar->addWidget(dpiCombo_);

    mainToolbar->addSeparator();
    mainToolbar->addAction(submitDocAction_);
    mainToolbar->addAction(submitAllAction_);
    mainToolbar->addSeparator();
    mainToolbar->addAction(refreshAction_);

    auto* spacer = new QWidget(this);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    mainToolbar->addWidget(spacer);

    jobsButton_ = new QToolButton(this);
    jobsButton_->setText(QStringLiteral("Idle"));
    jobsButton_->setCheckable(true);
    jobsButton_->setAutoRaise(true);
    jobsButton_->setToolTip(QStringLiteral("Toggle Background Jobs dock"));
    mainToolbar->addWidget(jobsButton_);

    // Central area: left thumbnail strip, right preview + page action bar
    auto* splitter = new QSplitter(Qt::Horizontal, this);

    strip_ = new ThumbnailStrip(splitter);
    strip_->setModel(model_);

    auto* rightPane = new QWidget(splitter);
    auto* rightLayout = new QVBoxLayout(rightPane);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(0);

    auto* pageBar = new QToolBar(QStringLiteral("Page Actions"), rightPane);
    pageBar->setMovable(false);
    pageBar->addAction(splitAction_);
    pageBar->addAction(mergeAction_);
    pageBar->addSeparator();
    pageBar->addAction(rotateLeftAction_);
    pageBar->addAction(rotateRightAction_);
    pageBar->addAction(rotate180Action_);
    pageBar->addSeparator();
    pageBar->addAction(replaceAction_);
    pageBar->addAction(insertBeforeAction_);
    pageBar->addAction(insertAfterAction_);
    pageBar->addSeparator();
    pageBar->addAction(deleteAction_);

    preview_ = new PagePreview(rightPane);

    rightLayout->addWidget(pageBar);
    rightLayout->addWidget(preview_, 1);

    splitter->addWidget(strip_);
    splitter->addWidget(rightPane);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({245, 915});

    setCentralWidget(splitter);

    // Background jobs dock (toggleable from toolbar)
    jobsDock_ = new JobsDock(jobList_, this);
    addDockWidget(Qt::BottomDockWidgetArea, jobsDock_);
    const bool showDockInitially = (jobList_ && jobList_->failedCount() > 0);
    jobsDock_->setVisible(showDockInitially);
    jobsButton_->setChecked(showDockInitially);
    connect(jobsButton_, &QToolButton::toggled, jobsDock_, &QDockWidget::setVisible);
    connect(jobsDock_, &QDockWidget::visibilityChanged, jobsButton_, &QToolButton::setChecked);

    // Status bar
    scannerStatusLabel_ = new QLabel(this);
    scanProgressBar_ = new QProgressBar(this);
    scanProgressBar_->setRange(0, 100);
    scanProgressBar_->setMaximumWidth(180);
    scanProgressBar_->setVisible(false);

    statusBar()->addPermanentWidget(scanProgressBar_);
    statusBar()->addPermanentWidget(scannerStatusLabel_);
}

ScanSettings MainWindow::currentScanSettings() const {
    ScanSettings settings;
    settings.colorMode = static_cast<ColorMode>(colorCombo_->currentData().toInt());
    settings.dpi = dpiCombo_->currentData().toInt();
    settings.widthMm = 216.0;
    settings.heightMm = 297.0;
    return settings;
}

void MainWindow::enqueueScan(const QueuedScan& request) {
    scanQueue_.enqueue(request);
    updateJobsIndicator();
    pumpScanQueue();
}

void MainWindow::pumpScanQueue() {
    if (activeScan_.has_value() || scanner_->isBusy() || scanQueue_.isEmpty()) {
        return;
    }
    activeScan_ = scanQueue_.dequeue();
    updateJobsIndicator();
    scanner_->scanPage(activeScan_->settings);
}

void MainWindow::onSelectionChanged() {
    updateActionStates();
    updatePreview();
}

void MainWindow::onBatchChanged() {
    updateActionStates();
    updatePreview();
}

void MainWindow::onPageMoved(int newRow) {
    strip_->selectRow(newRow);
    updateActionStates();
    updatePreview();
}

void MainWindow::onContextMenuRequested(int row, const QPoint& globalPos) {
    strip_->selectRow(row);
    updateActionStates();

    QMenu menu(this);
    if (model_->canSplitBefore(row)) {
        menu.addAction(splitAction_);
    } else if (model_->canMergeWithPrevious(row)) {
        menu.addAction(mergeAction_);
    }
    if (!menu.isEmpty()) {
        menu.addSeparator();
    }
    menu.addAction(rotateLeftAction_);
    menu.addAction(rotateRightAction_);
    menu.addAction(rotate180Action_);
    menu.addSeparator();
    menu.addAction(replaceAction_);
    menu.addAction(insertBeforeAction_);
    menu.addAction(insertAfterAction_);
    menu.addSeparator();
    menu.addAction(deleteAction_);

    menu.exec(globalPos);
}

void MainWindow::onScanClicked() {
    requestAppendScan(false);
}

void MainWindow::onSubmitDocumentClicked() {
    if (!jobList_) {
        return;
    }
    const int row = strip_->selectedRow();
    if (row < 0 || row >= model_->rowCount()) {
        return;
    }
    const auto groupOpt = model_->batch().documentGroupForPage(static_cast<std::size_t>(row));
    if (!groupOpt.has_value() || groupOpt->pages.empty()) {
        return;
    }
    for (const Page& p : groupOpt->pages) {
        if (jobList_->isPageInFlight(p.id)) {
            return;
        }
    }
    jobList_->submitDocument(*groupOpt);
    statusBar()->showMessage(
        QStringLiteral("Submitted Document %1 (%2 %3) for PDF/A & upload.")
            .arg(groupOpt->documentIndex + 1)
            .arg(groupOpt->pages.size())
            .arg(groupOpt->pages.size() == 1 ? QStringLiteral("page") : QStringLiteral("pages")),
        4000);
}

void MainWindow::onSubmitAllClicked() {
    if (!jobList_) {
        return;
    }
    const auto docs = model_->batch().documents();
    int submittedCount = 0;
    for (const DocumentGroup& group : docs) {
        bool anyInFlight = false;
        for (const Page& p : group.pages) {
            if (jobList_->isPageInFlight(p.id)) {
                anyInFlight = true;
                break;
            }
        }
        if (!anyInFlight && !group.pages.empty()) {
            jobList_->submitDocument(group);
            ++submittedCount;
        }
    }
    if (submittedCount > 0) {
        statusBar()->showMessage(
            QStringLiteral("Submitted %1 %2 for PDF/A & upload.")
                .arg(submittedCount)
                .arg(submittedCount == 1 ? QStringLiteral("document") : QStringLiteral("documents")),
            4000);
    }
}

void MainWindow::onRefreshScannerClicked() {
    scanner_->refreshDevices();
}

void MainWindow::onSplitOrMergeClicked() {
    const int row = strip_->selectedRow();
    if (row < 0) {
        return;
    }
    if (model_->canSplitBefore(row)) {
        model_->splitBefore(row);
    } else if (model_->canMergeWithPrevious(row)) {
        model_->mergeWithPrevious(row);
    }
    strip_->selectRow(row);
}

void MainWindow::onRotateLeft() {
    rotateSelectedPage(-90);
}

void MainWindow::onRotateRight() {
    rotateSelectedPage(90);
}

void MainWindow::onRotate180() {
    rotateSelectedPage(180);
}

void MainWindow::rotateSelectedPage(int degreesClockwise) {
    const int row = strip_->selectedRow();
    if (row < 0 || row >= model_->rowCount()) {
        return;
    }

    const Page& page = model_->batch().at(static_cast<std::size_t>(row));
    QImage img(QString::fromStdString(page.imagePath.string()));
    if (img.isNull()) {
        statusBar()->showMessage(QStringLiteral("Unable to load page image for rotation."), 4000);
        return;
    }

    QTransform tf;
    tf.rotate(degreesClockwise);
    const QImage rotated = img.transformed(tf, Qt::SmoothTransformation);
    if (!saveImageAtomically(rotated, page.imagePath)) {
        statusBar()->showMessage(QStringLiteral("Failed to save rotated page image."), 4000);
        return;
    }

    model_->bumpPageRevision(row);
    if (ocrService_) {
        const Page& updated = model_->batch().at(static_cast<std::size_t>(row));
        ocrService_->startOrRestart(updated.id, updated.revision, updated.imagePath);
    }
    updatePreview();
}

void MainWindow::onDeletePage() {
    const int row = strip_->selectedRow();
    if (row < 0 || row >= model_->rowCount()) {
        return;
    }

    const Page pageCopy = model_->batch().at(static_cast<std::size_t>(row));
    if (ocrService_) {
        ocrService_->cancelAndDiscard(pageCopy.id);
    }
    model_->removePage(row);

    std::error_code ec;
    std::filesystem::remove(pageCopy.imagePath, ec);

    if (model_->rowCount() > 0) {
        strip_->selectRow(std::min(row, model_->rowCount() - 1));
    } else {
        preview_->clear();
    }
}

void MainWindow::onReplacePage() {
    const int row = strip_->selectedRow();
    if (row < 0 || row >= model_->rowCount()) {
        return;
    }
    QueuedScan req;
    req.settings = currentScanSettings();
    req.mode = ScanTargetMode::ReplacePage;
    req.targetPageId = model_->batch().at(static_cast<std::size_t>(row)).id;
    enqueueScan(req);
}

void MainWindow::onInsertBefore() {
    const int row = strip_->selectedRow();
    if (row < 0 || row >= model_->rowCount()) {
        return;
    }
    QueuedScan req;
    req.settings = currentScanSettings();
    req.mode = ScanTargetMode::InsertBeforePage;
    req.targetPageId = model_->batch().at(static_cast<std::size_t>(row)).id;
    enqueueScan(req);
}

void MainWindow::onInsertAfter() {
    const int row = strip_->selectedRow();
    if (row < 0 || row >= model_->rowCount()) {
        return;
    }
    QueuedScan req;
    req.settings = currentScanSettings();
    req.mode = ScanTargetMode::InsertAfterPage;
    req.targetPageId = model_->batch().at(static_cast<std::size_t>(row)).id;
    enqueueScan(req);
}

void MainWindow::onScanStarted() {
    scanProgressBar_->setValue(0);
    scanProgressBar_->setVisible(true);
    updateJobsIndicator();
}

void MainWindow::onScanProgress(int percent) {
    scanProgressBar_->setValue(std::clamp(percent, 0, 100));
}

void MainWindow::onPageScanned(const QImage& image) {
    scanProgressBar_->setVisible(false);

    const QueuedScan completed = activeScan_.value_or(QueuedScan{});
    activeScan_.reset();

    int selectedAfter = -1;

    if (completed.mode == ScanTargetMode::ReplacePage) {
        const int targetRow = model_->findRowById(completed.targetPageId);
        if (targetRow >= 0) {
            const std::filesystem::path targetPath =
                model_->batch().at(static_cast<std::size_t>(targetRow)).imagePath;
            if (saveImageAtomically(image, targetPath)) {
                model_->bumpPageRevision(targetRow);
                selectedAfter = targetRow;
            } else {
                statusBar()->showMessage(QStringLiteral("Failed to rewrite rescanned page PNG."), 5000);
            }
        }
    } else {
        const std::filesystem::path outPath = nextPageFilePath();
        if (!saveImageAtomically(image, outPath)) {
            statusBar()->showMessage(QStringLiteral("Failed to save scanned page PNG."), 5000);
        } else if (completed.mode == ScanTargetMode::InsertBeforePage) {
            const int targetRow = model_->findRowById(completed.targetPageId);
            const int insertAt = (targetRow >= 0) ? targetRow : model_->rowCount();
            selectedAfter = model_->insertPage(insertAt, outPath, false);
        } else if (completed.mode == ScanTargetMode::InsertAfterPage) {
            const int targetRow = model_->findRowById(completed.targetPageId);
            const int insertAt = (targetRow >= 0) ? (targetRow + 1) : model_->rowCount();
            selectedAfter = model_->insertPage(insertAt, outPath, false);
        } else {
            selectedAfter = model_->appendPage(outPath, completed.startsNewDocument);
        }
    }

    if (selectedAfter >= 0) {
        if (ocrService_) {
            const Page& page = model_->batch().at(static_cast<std::size_t>(selectedAfter));
            ocrService_->startOrRestart(page.id, page.revision, page.imagePath);
        }
        strip_->selectRow(selectedAfter);
    }

    updateScannerStatusLabel();
    updateJobsIndicator();
    pumpScanQueue();
}

void MainWindow::onScanFailed(const QString& errorMessage) {
    scanProgressBar_->setVisible(false);
    activeScan_.reset();
    statusBar()->showMessage(QStringLiteral("Scan failed: %1").arg(errorMessage), 6000);
    updateJobsIndicator();
    pumpScanQueue();
}

void MainWindow::onDevicesRefreshed(const QString& selectedDevice, const QStringList& allDevices) {
    updateScannerStatusLabel();
    if (selectedDevice.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("No SANE scanners found."), 5000);
    } else {
        statusBar()->showMessage(
            QStringLiteral("Selected scanner: %1 (%2 found)").arg(selectedDevice).arg(allDevices.size()), 5000);
    }
}

void MainWindow::onBackendStatus(const QString& message) {
    statusBar()->showMessage(message, 4000);
}

std::filesystem::path MainWindow::nextPageFilePath() {
    const QString name = QStringLiteral("page-%1.png").arg(nextFileCounter_++, 5, 10, QChar('0'));
    return sessionDir_ / name.toStdString();
}

bool MainWindow::saveImageAtomically(const QImage& image, const std::filesystem::path& targetPath) {
    const std::filesystem::path tmpPath = targetPath.string() + ".tmp.png";
    if (!image.save(QString::fromStdString(tmpPath.string()), "PNG")) {
        return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmpPath, targetPath, ec);
    if (ec) {
        std::filesystem::remove(tmpPath, ec);
        return false;
    }
    return true;
}

void MainWindow::updateActionStates() {
    const int row = strip_->selectedRow();
    const bool hasSelection = (row >= 0 && row < model_->rowCount());

    splitAction_->setEnabled(hasSelection && model_->canSplitBefore(row));
    mergeAction_->setEnabled(hasSelection && model_->canMergeWithPrevious(row));
    rotateLeftAction_->setEnabled(hasSelection);
    rotateRightAction_->setEnabled(hasSelection);
    rotate180Action_->setEnabled(hasSelection);
    replaceAction_->setEnabled(hasSelection);
    insertBeforeAction_->setEnabled(hasSelection);
    insertAfterAction_->setEnabled(hasSelection);
    deleteAction_->setEnabled(hasSelection);

    bool canSubmitDoc = false;
    if (jobList_ && hasSelection) {
        if (const auto groupOpt = model_->batch().documentGroupForPage(static_cast<std::size_t>(row))) {
            canSubmitDoc = !groupOpt->pages.empty();
            for (const Page& p : groupOpt->pages) {
                if (jobList_->isPageInFlight(p.id)) {
                    canSubmitDoc = false;
                    break;
                }
            }
        }
    }

    bool canSubmitAll = false;
    if (jobList_ && model_->rowCount() > 0) {
        for (const DocumentGroup& group : model_->batch().documents()) {
            bool anyInFlight = false;
            for (const Page& p : group.pages) {
                if (jobList_->isPageInFlight(p.id)) {
                    anyInFlight = true;
                    break;
                }
            }
            if (!anyInFlight && !group.pages.empty()) {
                canSubmitAll = true;
                break;
            }
        }
    }

    submitDocAction_->setEnabled(canSubmitDoc);
    submitAllAction_->setEnabled(canSubmitAll);
}

void MainWindow::updatePreview() {
    const int row = strip_->selectedRow();
    if (row < 0 || row >= model_->rowCount()) {
        preview_->clear();
        return;
    }
    const Page& page = model_->batch().at(static_cast<std::size_t>(row));
    preview_->setPageImage(QString::fromStdString(page.imagePath.string()));
}

void MainWindow::updateJobsIndicator() {
    QStringList parts;

    const int queuedScans = scanQueue_.size();
    if (activeScan_.has_value()) {
        parts << (queuedScans > 0
                      ? QStringLiteral("Scanning (+%1)").arg(queuedScans)
                      : QStringLiteral("Scanning"));
    } else if (queuedScans > 0) {
        parts << QStringLiteral("Scan queue: %1").arg(queuedScans);
    }

    const int ocrActive = ocrService_ ? ocrService_->activeOrQueuedCount() : 0;
    if (ocrActive > 0) {
        parts << QStringLiteral("OCR: %1").arg(ocrActive);
    }

    const int gsActive = pdfaPipeline_ ? pdfaPipeline_->activeOrQueuedCount() : 0;
    if (gsActive > 0) {
        parts << QStringLiteral("PDF/A: %1").arg(gsActive);
    }

    const int uploadActive = jobList_ ? jobList_->uploadingCount() : 0;
    if (uploadActive > 0) {
        parts << QStringLiteral("Upload: %1").arg(uploadActive);
    }

    const int failedCount = jobList_ ? jobList_->failedCount() : 0;
    if (failedCount > 0) {
        parts << QStringLiteral("Failed: %1").arg(failedCount);
    }

    if (!parts.isEmpty()) {
        jobsButton_->setText(parts.join(QStringLiteral(" · ")));
        return;
    }

    const int pages = model_->rowCount();
    const int docs = model_->batch().documentCount();
    if (pages == 0) {
        jobsButton_->setText(QStringLiteral("Idle"));
    } else {
        jobsButton_->setText(QStringLiteral("%1 %2 · %3 %4")
                                 .arg(docs)
                                 .arg(docs == 1 ? QStringLiteral("doc") : QStringLiteral("docs"))
                                 .arg(pages)
                                 .arg(pages == 1 ? QStringLiteral("page") : QStringLiteral("pages")));
    }
}

void MainWindow::updateScannerStatusLabel() {
    const QString dev = scanner_->cachedDeviceName();
    scannerStatusLabel_->setText(
        QStringLiteral("%1: %2")
            .arg(scanner_->backendName())
            .arg(dev.isEmpty() ? QStringLiteral("(not cached — click Refresh or Scan)") : dev));
}

} // namespace scanapp
