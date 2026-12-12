#pragma once

#include "model/BatchListModel.h"
#include "scan/ScannerBackend.h"

#include <QMainWindow>
#include <QQueue>
#include <filesystem>
#include <optional>

class QAction;
class QComboBox;
class QLabel;
class QProgressBar;
class QToolButton;

namespace scanapp {

class JobList;
class JobsDock;
class OcrService;
class PagePreview;
class PdfaPipeline;
class ThumbnailStrip;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(ScannerBackend* scanner,
                        OcrService* ocrService,
                        PdfaPipeline* pdfaPipeline,
                        JobList* jobList,
                        std::filesystem::path sessionDir,
                        QWidget* parent = nullptr);

    void setAllowClose(bool allow) { allowClose_ = allow; }
    void presentWindow();

public slots:
    void requestAppendScan(bool startsNewDocument = false);

signals:
    void quitRequested();

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void onSelectionChanged();
    void onBatchChanged();
    void onPageMoved(int newRow);
    void onContextMenuRequested(int row, const QPoint& globalPos);

    void onScanClicked();
    void onSubmitDocumentClicked();
    void onSubmitAllClicked();
    void onRefreshScannerClicked();
    void onSplitOrMergeClicked();
    void onRotateLeft();
    void onRotateRight();
    void onRotate180();
    void onDeletePage();
    void onReplacePage();
    void onInsertBefore();
    void onInsertAfter();

    void onScanStarted();
    void onScanProgress(int percent);
    void onPageScanned(const QImage& image);
    void onScanFailed(const QString& errorMessage);
    void onDevicesRefreshed(const QString& selectedDevice, const QStringList& allDevices);
    void onBackendStatus(const QString& message);

private:
    enum class ScanTargetMode {
        Append,
        ReplacePage,
        InsertBeforePage,
        InsertAfterPage,
    };

    struct QueuedScan {
        ScanSettings settings;
        ScanTargetMode mode = ScanTargetMode::Append;
        std::uint64_t targetPageId = 0;
        bool startsNewDocument = false;
    };

    void setupUi();
    void setupActions();
    ScanSettings currentScanSettings() const;
    void enqueueScan(const QueuedScan& request);
    void pumpScanQueue();
    void rotateSelectedPage(int degreesClockwise);
    std::filesystem::path nextPageFilePath();
    bool saveImageAtomically(const QImage& image, const std::filesystem::path& targetPath);
    void updateActionStates();
    void updatePreview();
    void updateJobsIndicator();
    void updateScannerStatusLabel();

    ScannerBackend* scanner_ = nullptr;
    OcrService* ocrService_ = nullptr;
    PdfaPipeline* pdfaPipeline_ = nullptr;
    JobList* jobList_ = nullptr;
    std::filesystem::path sessionDir_;
    BatchListModel* model_ = nullptr;
    ThumbnailStrip* strip_ = nullptr;
    PagePreview* preview_ = nullptr;
    JobsDock* jobsDock_ = nullptr;

    QComboBox* colorCombo_ = nullptr;
    QComboBox* dpiCombo_ = nullptr;
    QToolButton* jobsButton_ = nullptr;
    QLabel* scannerStatusLabel_ = nullptr;
    QProgressBar* scanProgressBar_ = nullptr;

    QAction* scanAction_ = nullptr;
    QAction* submitDocAction_ = nullptr;
    QAction* submitAllAction_ = nullptr;
    QAction* refreshAction_ = nullptr;

    QAction* splitAction_ = nullptr;
    QAction* mergeAction_ = nullptr;
    QAction* rotateLeftAction_ = nullptr;
    QAction* rotateRightAction_ = nullptr;
    QAction* rotate180Action_ = nullptr;
    QAction* replaceAction_ = nullptr;
    QAction* insertBeforeAction_ = nullptr;
    QAction* insertAfterAction_ = nullptr;
    QAction* deleteAction_ = nullptr;

    QQueue<QueuedScan> scanQueue_;
    std::optional<QueuedScan> activeScan_;
    std::uint64_t nextFileCounter_ = 1;
    bool allowClose_ = false;
};

} // namespace scanapp
