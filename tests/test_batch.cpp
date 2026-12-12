#include "model/Batch.h"
#include "scan/ScannerBackend.h"

#include <QtTest/QtTest>

namespace {

class BatchTests : public QObject {
    Q_OBJECT

private slots:
    void appendAndDocuments() {
        scanapp::Batch batch;
        QCOMPARE(batch.size(), std::size_t{0});
        QCOMPARE(batch.documentCount(), 0);

        batch.appendPage("/tmp/p1.png", true); // index 0 normalized to false
        QCOMPARE(batch.at(0).startsNewDocument, false);
        QCOMPARE(batch.documentCount(), 1);

        batch.appendPage("/tmp/p2.png", false);
        batch.appendPage("/tmp/p3.png", true);
        batch.appendPage("/tmp/p4.png", false);

        QCOMPARE(batch.size(), std::size_t{4});
        QCOMPARE(batch.documentCount(), 2);

        const auto docs = batch.documents();
        QCOMPARE(docs.size(), std::size_t{2});
        QCOMPARE(docs[0].pages.size(), std::size_t{2});
        QCOMPARE(docs[1].pages.size(), std::size_t{2});
        QCOMPARE(batch.documentIndexForPage(0), 0);
        QCOMPARE(batch.documentIndexForPage(1), 0);
        QCOMPARE(batch.documentIndexForPage(2), 1);
        QCOMPARE(batch.documentIndexForPage(3), 1);
        QCOMPARE(batch.pageIndexInDocument(2), 0);
        QCOMPARE(batch.pageIndexInDocument(3), 1);
    }

    void splitAndMerge() {
        scanapp::Batch batch;
        batch.appendPage("/tmp/p1.png");
        batch.appendPage("/tmp/p2.png");
        batch.appendPage("/tmp/p3.png");

        QVERIFY(!batch.canSplitBefore(0));
        QVERIFY(!batch.splitBefore(0));
        QVERIFY(batch.canSplitBefore(1));
        QVERIFY(batch.splitBefore(1));
        QCOMPARE(batch.documentCount(), 2);
        QVERIFY(!batch.canSplitBefore(1));
        QVERIFY(batch.canMergeWithPrevious(1));

        QVERIFY(batch.mergeWithPrevious(1));
        QCOMPARE(batch.documentCount(), 1);
        QVERIFY(!batch.canMergeWithPrevious(1));
    }

    void moveCarriesStartsNewDocumentFlagAndNormalizesFirst() {
        scanapp::Batch batch;
        batch.appendPage("/tmp/p1.png");
        batch.appendPage("/tmp/p2.png");
        batch.appendPage("/tmp/p3.png", true);
        batch.appendPage("/tmp/p4.png");

        // Move page 3 (startsNewDocument=true) to index 1 -> carries flag with it.
        QVERIFY(batch.movePage(2, 1));
        QCOMPARE(batch.at(1).imagePath.string(), std::string("/tmp/p3.png"));
        QCOMPARE(batch.at(1).startsNewDocument, true);
        QCOMPARE(batch.documentCount(), 2);
        QCOMPARE(batch.documents()[0].pages.size(), std::size_t{1});
        QCOMPARE(batch.documents()[1].pages.size(), std::size_t{3});

        // Move page at index 1 (startsNewDocument=true) to index 0 -> normalized to false.
        QVERIFY(batch.movePage(1, 0));
        QCOMPARE(batch.at(0).imagePath.string(), std::string("/tmp/p3.png"));
        QCOMPARE(batch.at(0).startsNewDocument, false);
        QCOMPARE(batch.documentCount(), 1);
    }

    void deletePreservesDocumentBoundary() {
        scanapp::Batch batch;
        batch.appendPage("/tmp/p1.png");
        batch.appendPage("/tmp/p2.png", true);
        batch.appendPage("/tmp/p3.png");

        // Deleting p2 (the start of doc 2) keeps p3 as the start of doc 2.
        QVERIFY(batch.removePage(1));
        QCOMPARE(batch.size(), std::size_t{2});
        QCOMPARE(batch.at(1).imagePath.string(), std::string("/tmp/p3.png"));
        QCOMPARE(batch.at(1).startsNewDocument, true);
        QCOMPARE(batch.documentCount(), 2);

        // Deleting index 0 makes p3 the new index 0 and normalizes startsNewDocument to false.
        QVERIFY(batch.removePage(0));
        QCOMPARE(batch.size(), std::size_t{1});
        QCOMPARE(batch.at(0).startsNewDocument, false);
        QCOMPARE(batch.documentCount(), 1);
    }

    void insertAndReplace() {
        scanapp::Batch batch;
        batch.appendPage("/tmp/p1.png");
        batch.appendPage("/tmp/p3.png");
        batch.insertPage(1, "/tmp/p2.png");

        QCOMPARE(batch.size(), std::size_t{3});
        QCOMPARE(batch.at(1).imagePath.string(), std::string("/tmp/p2.png"));
        QCOMPARE(batch.at(1).revision, 0);

        QVERIFY(batch.replacePageImage(1, "/tmp/p2_rescan.png"));
        QCOMPARE(batch.at(1).imagePath.string(), std::string("/tmp/p2_rescan.png"));
        QCOMPARE(batch.at(1).revision, 1);

        QVERIFY(batch.bumpRevision(1));
        QCOMPARE(batch.at(1).revision, 2);
    }

    void preferredDeviceSelection() {
        const QStringList devices = {
            QStringLiteral("v4l:/dev/video0"),
            QStringLiteral("pixma:04A91912_123456"),
            QStringLiteral("net:localhost:pixma:04A91912_123456"),
        };
        QCOMPARE(scanapp::ScannerBackend::selectPreferredDevice(devices),
                 QStringLiteral("net:localhost:pixma:04A91912_123456"));

        const QStringList netOnly = {
            QStringLiteral("epson2:usb"),
            QStringLiteral("net:192.168.1.5:escl:foo"),
        };
        QCOMPARE(scanapp::ScannerBackend::selectPreferredDevice(netOnly),
                 QStringLiteral("net:192.168.1.5:escl:foo"));
    }
};

} // namespace

int runBatchTests(int argc, char** argv) {
    BatchTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "test_batch.moc"
