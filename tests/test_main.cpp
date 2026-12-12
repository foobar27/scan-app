#include <QGuiApplication>
#include <QtTest/QtTest>

int runBatchTests(int argc, char** argv);
int runOcrPdfaTests(int argc, char** argv);
int runWebDavTests(int argc, char** argv);
int runEventTests(int argc, char** argv);

int main(int argc, char** argv) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QGuiApplication app(argc, argv);
    int status = 0;
    status |= runBatchTests(argc, argv);
    status |= runOcrPdfaTests(argc, argv);
    status |= runWebDavTests(argc, argv);
    status |= runEventTests(argc, argv);
    return status;
}
