#include <QtTest>

#include <QComboBox>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QPlainTextEdit>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTemporaryDir>

#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>

#include "TestJobs.h"
#include "core/Database.h"
#include "processing/Capabilities.h"
#include "processing/HelperRuntime.h"
#include "processing/JobManager.h"
#include "ui/AnnotationDialog.h"

using namespace df;

namespace {
QString fixturePath(const QString &name)
{
    return QStringLiteral(DOCFORGE_FIXTURE_DIR) + QLatin1Char('/') + name;
}

QByteArray hashFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(&file);
    return hash.result();
}

int annotationCount(const QString &path, int page, QStringList *subtypes)
{
    QPDF pdf;
    pdf.processFile(QFile::encodeName(path).constData());
    QPDFPageDocumentHelper helper(pdf);
    auto pages = helper.getAllPages();
    const QPDFObjectHandle annots =
        pages.at(size_t(page)).getObjectHandle().getKey("/Annots");
    if (!annots.isArray())
        return 0;
    for (int index = 0; index < annots.getArrayNItems(); ++index) {
        const QPDFObjectHandle annot = annots.getArrayItem(index);
        if (subtypes)
            subtypes->append(QString::fromStdString(
                annot.getKey("/Subtype").getName()));
    }
    return annots.getArrayNItems();
}
}  // namespace

class TestAnnotationWorkflow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void addsAndPreservesAnnotations();
};

void TestAnnotationWorkflow::initTestCase()
{
    const QString venv =
        QStringLiteral(DOCFORGE_SOURCE_DIR) + QStringLiteral("/.venv/bin/python");
    if (QFileInfo::exists(venv))
        qputenv("DOCFORGE_HELPER_PYTHON", venv.toUtf8());
    if (!HelperRuntime::instance().available()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS"))
            QFAIL("The annotation helper runtime is required");
        QSKIP("The helper runtime is not available");
    }
}

void TestAnnotationWorkflow::cleanupTestCase() {}

void TestAnnotationWorkflow::addsAndPreservesAnnotations()
{
    QTemporaryDir home;
    QTemporaryDir output;
    QVERIFY(home.isValid());
    QVERIFY(output.isValid());
    qputenv("DOCFORGE_DESKTOP_HOME", home.path().toUtf8());

    const QString source = fixturePath(QStringLiteral("form.pdf"));
    const QByteArray sourceHash = hashFile(source);
    Database database;
    QString error;
    QVERIFY2(database.open(home.filePath(QStringLiteral("annotation.db")), &error),
             qPrintable(error));
    JobManager jobs(&database, Capabilities::detect());

    AnnotationDialog dialog(&jobs, source, 1, 0, output.path());
    auto *type = dialog.findChild<QComboBox *>(QStringLiteral("AnnotationType"));
    auto *x = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("AnnotationX"));
    auto *y = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("AnnotationY"));
    auto *width =
        dialog.findChild<QDoubleSpinBox *>(QStringLiteral("AnnotationWidth"));
    auto *height =
        dialog.findChild<QDoubleSpinBox *>(QStringLiteral("AnnotationHeight"));
    auto *contents =
        dialog.findChild<QPlainTextEdit *>(QStringLiteral("AnnotationContents"));
    QVERIFY(type && x && y && width && height && contents);
    type->setCurrentIndex(type->findData(QStringLiteral("square")));
    x->setValue(80);
    y->setValue(90);
    width->setValue(160);
    height->setValue(60);
    contents->setPlainText(QStringLiteral("Acceptance square annotation"));
    const QJsonObject plan = dialog.plan();
    QCOMPARE(plan.value(QStringLiteral("adds")).toArray().size(), 1);

    QSignalSpy outputSpy(&dialog, &AnnotationDialog::openOutputRequested);
    const QString target = output.filePath(QStringLiteral("form-annotated.pdf"));
    const quint64 jobId = dialog.submitTo(target, &error);
    QVERIFY2(jobId != 0, qPrintable(error));
    JobInfo info;
    QVERIFY(test::waitForJob(&jobs, jobId, &info));
    QCOMPARE(info.state, JobState::Succeeded);
    QCOMPARE(info.outputs.size(), 1);
    const QString exported = info.outputs.front();
    QVERIFY(QFileInfo::exists(exported));
    QTRY_COMPARE(outputSpy.count(), 1);

    QStringList subtypes;
    QCOMPARE(annotationCount(exported, 0, &subtypes), 2);
    QVERIFY(subtypes.contains(QStringLiteral("/Widget")));
    QVERIFY(subtypes.contains(QStringLiteral("/Square")));

    // The pre-existing AcroForm field is preserved.
    QPDF pdf;
    pdf.processFile(QFile::encodeName(exported).constData());
    const QPDFObjectHandle acroForm =
        pdf.getRoot().getKey("/AcroForm").getKey("/Fields");
    QVERIFY(acroForm.isArray());
    QCOMPARE(acroForm.getArrayNItems(), 1);
    QCOMPARE(QString::fromStdString(
                 acroForm.getArrayItem(0).getKey("/FT").getName()),
             QStringLiteral("/Tx"));
    QCOMPARE(hashFile(source), sourceHash);
}

QTEST_MAIN(TestAnnotationWorkflow)

#include "tst_annotationworkflow.moc"
