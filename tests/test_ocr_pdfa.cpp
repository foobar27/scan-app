#include "ocr/OcrService.h"
#include "pdf/PdfaPipeline.h"

#include <QFont>
#include <QImage>
#include <QPainter>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#include <filesystem>

namespace {

std::filesystem::path writeTestLetterPng(const std::filesystem::path& path, const QString& text) {
    QImage img(800, 1100, QImage::Format_RGB32);
    img.fill(Qt::white);

    QPainter p(&img);
    p.setPen(Qt::black);
    p.setFont(QFont(QStringLiteral("Sans Serif"), 24));
    p.drawText(QRect(60, 80, 680, 120), Qt::AlignLeft | Qt::TextWordWrap, text);
    p.end();

    img.save(QString::fromStdString(path.string()), "PNG");
    return path;
}

class OcrPdfaTests : public QObject {
    Q_OBJECT

private slots:
    void ghostscriptArgsMatchSpec() {
        const std::filesystem::path out = "/tmp/out.pdf";
        const std::vector<std::filesystem::path> inputs = {"/tmp/p1.pdf", "/tmp/p2.pdf"};
        const QStringList args = scanapp::PdfaPipeline::buildGhostscriptArgs(out, inputs);

        QVERIFY(args.contains(QStringLiteral("-dPDFA=2")));
        QVERIFY(args.contains(QStringLiteral("-sColorConversionStrategy=RGB")));
        QVERIFY(args.contains(QStringLiteral("-sDEVICE=pdfwrite")));
        QVERIFY(args.contains(QStringLiteral("-dPDFACompatibilityPolicy=1")));
        QVERIFY(args.contains(QStringLiteral("-dDownsampleColorImages=false")));
        QVERIFY(args.contains(QStringLiteral("-dDownsampleGrayImages=false")));
        QVERIFY(args.contains(QStringLiteral("-dAutoFilterColorImages=false")));
        QVERIFY(args.contains(QStringLiteral("-dColorImageFilter=/DCTEncode")));
        QVERIFY(args.contains(QStringLiteral("-dAutoFilterGrayImages=false")));
        QVERIFY(args.contains(QStringLiteral("-dGrayImageFilter=/DCTEncode")));
        QVERIFY(args.contains(QStringLiteral("-dJPEGQ=85")));
        QVERIFY(args.contains(QStringLiteral("-sOutputFile=/tmp/out.pdf")));
        QCOMPARE(args.at(args.size() - 2), QStringLiteral("/tmp/p1.pdf"));
        QCOMPARE(args.at(args.size() - 1), QStringLiteral("/tmp/p2.pdf"));
    }

    void cancelAndDiscardStopsOcr() {
        if (QStandardPaths::findExecutable(QStringLiteral("tesseract")).isEmpty()) {
            QSKIP("tesseract not installed");
        }

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::filesystem::path base(dir.path().toStdString());
        const auto pagePath = writeTestLetterPng(base / "cancel.png", QStringLiteral("Cancel me immediately"));

        scanapp::OcrService ocr(base / "ocr", 4);
        QSignalSpy finishedSpy(&ocr, &scanapp::OcrService::pageOcrFinished);

        ocr.startOrRestart(42, 0, pagePath);
        ocr.cancelAndDiscard(42);

        QTest::qWait(300);
        QCOMPARE(finishedSpy.count(), 0);
        QVERIFY(!ocr.record(42).has_value());
        QCOMPARE(ocr.activeOrQueuedCount(), 0);
    }

    void endToEndOcrAndPdfaPreservesGlyphLessFont() {
        if (QStandardPaths::findExecutable(QStringLiteral("tesseract")).isEmpty()
            || QStandardPaths::findExecutable(QStringLiteral("gs")).isEmpty()) {
            QSKIP("tesseract or gs not installed");
        }

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::filesystem::path base(dir.path().toStdString());
        const auto p1 = writeTestLetterPng(base / "page1.png",
                                           QStringLiteral("Invoice 2026-1001 Rechnung Facture"));
        const auto p2 = writeTestLetterPng(base / "page2.png",
                                           QStringLiteral("Second page summary archive"));

        scanapp::OcrService ocr(base / "ocr", 4);
        QSignalSpy ocrFinished(&ocr, &scanapp::OcrService::pageOcrFinished);
        QSignalSpy ocrFailed(&ocr, &scanapp::OcrService::pageOcrFailed);

        ocr.startOrRestart(1, 0, p1);
        ocr.startOrRestart(2, 0, p2);

        QVERIFY(QTest::qWaitFor([&]() { return ocrFinished.count() == 2 || ocrFailed.count() > 0; }, 20000));
        QCOMPARE(ocrFailed.count(), 0);
        QCOMPARE(ocrFinished.count(), 2);

        const auto rec1 = ocr.record(1);
        const auto rec2 = ocr.record(2);
        QVERIFY(rec1.has_value() && rec1->status == scanapp::OcrStatus::Completed);
        QVERIFY(rec2.has_value() && rec2->status == scanapp::OcrStatus::Completed);

        scanapp::PdfaPipeline pdfa;
        QSignalSpy mergeOk(&pdfa, &scanapp::PdfaPipeline::mergeSucceeded);
        QSignalSpy mergeFail(&pdfa, &scanapp::PdfaPipeline::mergeFailed);

        const std::filesystem::path outPdf = base / "merged-pdfa.pdf";
        pdfa.enqueueMerge(scanapp::PdfaMergeRequest{
            .jobId = 1,
            .inputPdfs = {rec1->pdfPath, rec2->pdfPath},
            .outputPdf = outPdf,
        });

        QVERIFY(QTest::qWaitFor([&]() { return mergeOk.count() == 1 || mergeFail.count() > 0; }, 15000));
        QCOMPARE(mergeFail.count(), 0);
        QCOMPARE(mergeOk.count(), 1);
        QVERIFY(std::filesystem::exists(outPdf));
        QVERIFY(std::filesystem::file_size(outPdf) > 0);

        if (!QStandardPaths::findExecutable(QStringLiteral("pdffonts")).isEmpty()) {
            QProcess pdffonts;
            pdffonts.start(QStringLiteral("pdffonts"), {QString::fromStdString(outPdf.string())});
            QVERIFY(pdffonts.waitForFinished(5000));
            const QString out = QString::fromUtf8(pdffonts.readAllStandardOutput());
            QVERIFY2(out.contains(QStringLiteral("GlyphLessFont")),
                     qPrintable(QStringLiteral("Expected GlyphLessFont in pdffonts output:\n%1").arg(out)));
        }
    }
};

} // namespace

int runOcrPdfaTests(int argc, char** argv) {
    OcrPdfaTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "test_ocr_pdfa.moc"
