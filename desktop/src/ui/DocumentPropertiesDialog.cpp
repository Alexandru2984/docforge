#include "ui/DocumentPropertiesDialog.h"

#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLocale>
#include <QPdfDocument>
#include <QVBoxLayout>

#include "pdf/PdfTab.h"

namespace df {
namespace {

QString metaText(PdfTab *tab, QPdfDocument::MetaDataField field)
{
    const QVariant value = tab->metaData(field);
    if (!value.isValid() || value.isNull())
        return QStringLiteral("—");
    if (value.typeId() == QMetaType::QDateTime) {
        const QDateTime date = value.toDateTime();
        return date.isValid() ? QLocale().toString(date, QLocale::ShortFormat)
                              : QStringLiteral("—");
    }
    const QString text = value.toString().trimmed();
    return text.isEmpty() ? QStringLiteral("—") : text;
}

QString sizeText(const QSizeF &points)
{
    if (points.width() <= 0 || points.height() <= 0)
        return QStringLiteral("—");
    const double widthMm = points.width() * 25.4 / 72.0;
    const double heightMm = points.height() * 25.4 / 72.0;
    return QStringLiteral("%1 × %2 mm (%3 × %4 pt)")
        .arg(widthMm, 0, 'f', 1)
        .arg(heightMm, 0, 'f', 1)
        .arg(points.width(), 0, 'f', 0)
        .arg(points.height(), 0, 'f', 0);
}

}  // namespace

DocumentPropertiesDialog::DocumentPropertiesDialog(PdfTab *tab, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Document properties"));
    resize(620, 560);

    auto *layout = new QVBoxLayout(this);

    auto *fileGroup = new QGroupBox(tr("File"), this);
    auto *fileForm = new QFormLayout(fileGroup);
    const QFileInfo info(tab ? tab->filePath() : QString());
    fileForm->addRow(tr("Name"), new QLabel(info.fileName(), this));
    fileForm->addRow(tr("Folder"), new QLabel(info.absolutePath(), this));
    fileForm->addRow(tr("Size"),
                     new QLabel(QLocale().formattedDataSize(
                                    info.size(), 2, QLocale::DataSizeTraditionalFormat),
                                this));
    fileForm->addRow(tr("Modified"),
                     new QLabel(info.exists()
                                    ? QLocale().toString(info.lastModified(),
                                                         QLocale::ShortFormat)
                                    : QStringLiteral("—"),
                                this));
    layout->addWidget(fileGroup);

    auto *documentGroup = new QGroupBox(tr("Document"), this);
    auto *documentForm = new QFormLayout(documentGroup);
    documentForm->addRow(tr("Pages"),
                         new QLabel(tab ? QString::number(tab->pageCount())
                                        : QStringLiteral("—"),
                                    this));
    QSizeF firstPage;
    if (tab && tab->document() && tab->pageCount() > 0)
        firstPage = tab->document()->pagePointSize(0);
    documentForm->addRow(tr("First page size"), new QLabel(sizeText(firstPage), this));
    layout->addWidget(documentGroup);

    auto *metaGroup = new QGroupBox(tr("Metadata"), this);
    auto *metaForm = new QFormLayout(metaGroup);
    metaForm->addRow(tr("Title"),
                     new QLabel(tab ? metaText(tab, QPdfDocument::MetaDataField::Title)
                                    : QStringLiteral("—"),
                                this));
    metaForm->addRow(tr("Author"),
                     new QLabel(tab ? metaText(tab, QPdfDocument::MetaDataField::Author)
                                    : QStringLiteral("—"),
                                this));
    metaForm->addRow(tr("Subject"),
                     new QLabel(tab ? metaText(tab, QPdfDocument::MetaDataField::Subject)
                                    : QStringLiteral("—"),
                                this));
    metaForm->addRow(tr("Keywords"),
                     new QLabel(tab ? metaText(tab, QPdfDocument::MetaDataField::Keywords)
                                    : QStringLiteral("—"),
                                this));
    metaForm->addRow(tr("Creator"),
                     new QLabel(tab ? metaText(tab, QPdfDocument::MetaDataField::Creator)
                                    : QStringLiteral("—"),
                                this));
    metaForm->addRow(tr("Producer"),
                     new QLabel(tab ? metaText(tab, QPdfDocument::MetaDataField::Producer)
                                    : QStringLiteral("—"),
                                this));
    metaForm->addRow(tr("Created"),
                     new QLabel(tab
                                    ? metaText(tab,
                                               QPdfDocument::MetaDataField::CreationDate)
                                    : QStringLiteral("—"),
                                this));
    metaForm->addRow(tr("Modified"),
                     new QLabel(tab
                                    ? metaText(tab,
                                               QPdfDocument::MetaDataField::ModificationDate)
                                    : QStringLiteral("—"),
                                this));
    layout->addWidget(metaGroup);
    layout->addStretch();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

}  // namespace df
