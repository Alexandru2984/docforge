#include "ui/PrintDialog.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPageSize>
#include <QPdfDocument>
#include <QPrintDialog>
#include <QPrintPreviewDialog>
#include <QPrinter>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace df {

PrintDialog::PrintDialog(QPdfDocument *document, const QString &sourcePath,
                         int currentPage, QWidget *parent)
    : QDialog(parent),
      m_document(document),
      m_sourcePath(sourcePath),
      m_currentPage(currentPage)
{
    setWindowTitle(tr("Print"));
    resize(680, 430);
    buildUi();
}

void PrintDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(
        tr("Printing is explicit. The preview and print actions never send a "
           "document without your confirmation. The print-ready PDF uses the "
           "same page range, scaling and paper settings."), this);
    hint->setWordWrap(true);
    hint->setProperty("role", "muted");
    layout->addWidget(hint);
    auto *form = new QFormLayout;
    m_pages = new QLineEdit(this);
    m_pages->setObjectName(QStringLiteral("PrintPages"));
    m_pages->setText(QStringLiteral("1-z"));
    auto *current = new QPushButton(tr("Current page"), this);
    auto *rangeRow = new QHBoxLayout;
    rangeRow->addWidget(m_pages, 1);
    rangeRow->addWidget(current);
    form->addRow(tr("Pages"), rangeRow);
    m_paper = new QComboBox(this);
    m_paper->setObjectName(QStringLiteral("PrintPaper"));
    m_paper->addItem(QStringLiteral("A4"), int(QPageSize::A4));
    m_paper->addItem(QStringLiteral("A3"), int(QPageSize::A3));
    m_paper->addItem(QStringLiteral("A5"), int(QPageSize::A5));
    m_paper->addItem(QStringLiteral("Letter"), int(QPageSize::Letter));
    m_paper->addItem(QStringLiteral("Legal"), int(QPageSize::Legal));
    form->addRow(tr("Paper size"), m_paper);
    m_orientation = new QComboBox(this);
    m_orientation->addItem(tr("Portrait"), int(QPageLayout::Portrait));
    m_orientation->addItem(tr("Landscape"), int(QPageLayout::Landscape));
    form->addRow(tr("Orientation"), m_orientation);
    m_scale = new QComboBox(this);
    m_scale->setObjectName(QStringLiteral("PrintScale"));
    m_scale->addItem(tr("Fit to page"), int(PrintOptions::Scale::Fit));
    m_scale->addItem(tr("Actual size"), int(PrintOptions::Scale::Actual));
    m_scale->addItem(tr("Custom scale"), int(PrintOptions::Scale::Custom));
    form->addRow(tr("Scaling"), m_scale);
    m_scalePercent = new QDoubleSpinBox(this);
    m_scalePercent->setRange(10, 400);
    m_scalePercent->setValue(100);
    m_scalePercent->setSuffix(tr("%"));
    form->addRow(tr("Custom scale"), m_scalePercent);
    m_margins = new QSpinBox(this);
    m_margins->setRange(0, 80);
    m_margins->setValue(10);
    m_margins->setSuffix(tr(" mm"));
    form->addRow(tr("Margins"), m_margins);
    m_copies = new QSpinBox(this);
    m_copies->setRange(1, 99);
    m_copies->setValue(1);
    form->addRow(tr("Copies"), m_copies);
    layout->addLayout(form);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("PrintStatus"));
    m_status->setWordWrap(true);
    m_status->setProperty("role", "muted");
    layout->addWidget(m_status);
    auto *buttons = new QHBoxLayout;
    auto *previewButton = new QPushButton(tr("Preview"), this);
    auto *printButton = new QPushButton(tr("Print…"), this);
    printButton->setProperty("accent", true);
    auto *saveButton = new QPushButton(tr("Save print-ready PDF…"), this);
    auto *close = new QPushButton(tr("Close"), this);
    buttons->addWidget(previewButton);
    buttons->addWidget(printButton);
    buttons->addWidget(saveButton);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addLayout(buttons);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    connect(current, &QPushButton::clicked, this, [this] {
        m_pages->setText(QString::number(std::max(1, m_currentPage + 1)));
    });
    connect(m_scale, &QComboBox::currentIndexChanged, this,
            [this] { updateScaleControls(); });
    connect(previewButton, &QPushButton::clicked, this,
            &PrintDialog::preview);
    connect(printButton, &QPushButton::clicked, this, &PrintDialog::print);
    connect(saveButton, &QPushButton::clicked, this, &PrintDialog::save);
    if (!m_document || m_document->status() != QPdfDocument::Status::Ready)
        m_status->setText(tr("The document is not ready for printing."));
    else
        m_status->setText(tr("%1 page(s) available.").arg(m_document->pageCount()));
    updateScaleControls();
}

PrintOptions PrintDialog::options() const
{
    PrintOptions value;
    value.pages = m_pages->text().trimmed().isEmpty() ? QStringLiteral("1-z")
                                                       : m_pages->text().trimmed();
    value.paperSize = QPageSize::PageSizeId(m_paper->currentData().toInt());
    value.orientation =
        QPageLayout::Orientation(m_orientation->currentData().toInt());
    value.scale = PrintOptions::Scale(m_scale->currentData().toInt());
    value.scalePercent = m_scalePercent->value();
    value.marginsMm = QMarginsF(m_margins->value(), m_margins->value(),
                                m_margins->value(), m_margins->value());
    value.copies = m_copies->value();
    return value;
}

void PrintDialog::updateScaleControls()
{
    m_scalePercent->setEnabled(
        PrintOptions::Scale(m_scale->currentData().toInt()) ==
        PrintOptions::Scale::Custom);
}

void PrintDialog::preview()
{
    if (!m_document || m_document->status() != QPdfDocument::Status::Ready) {
        m_status->setText(tr("The document is not ready for printing."));
        return;
    }
    QPrinter printer(QPrinter::HighResolution);
    PrintService::configurePrinter(&printer, options());
    QPrintPreviewDialog preview(&printer, this);
    connect(&preview, &QPrintPreviewDialog::paintRequested, this,
            [this](QPrinter *target) {
                QString error;
                PrintService::paint(m_document, target, options(), &error);
                if (!error.isEmpty())
                    m_status->setText(error);
            });
    preview.exec();
}

void PrintDialog::print()
{
    if (!m_document || m_document->status() != QPdfDocument::Status::Ready) {
        m_status->setText(tr("The document is not ready for printing."));
        return;
    }
    QPrinter printer(QPrinter::HighResolution);
    PrintService::configurePrinter(&printer, options());
    QPrintDialog dialog(&printer, this);
    dialog.setOption(QAbstractPrintDialog::PrintPageRange, true);
    if (dialog.exec() != QDialog::Accepted)
        return;
    PrintOptions value = options();
    value.copies = std::max(1, printer.copyCount());
    QString error;
    if (!PrintService::paint(m_document, &printer, value, &error)) {
        m_status->setText(error);
        QMessageBox::warning(this, tr("Printing failed"), error);
        return;
    }
    m_status->setText(tr("The print job was submitted."));
}

void PrintDialog::save()
{
    if (!m_document || m_document->status() != QPdfDocument::Status::Ready) {
        m_status->setText(tr("The document is not ready for printing."));
        return;
    }
    const QFileInfo source(m_sourcePath);
    const QString suggested =
        source.dir().filePath(source.completeBaseName() + QStringLiteral("-print.pdf"));
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save print-ready PDF"), suggested,
        tr("PDF documents (*.pdf)"));
    if (path.isEmpty())
        return;
    QString error;
    if (!saveToPdf(path, &error)) {
        m_status->setText(error);
        QMessageBox::warning(this, tr("Print-ready PDF failed"), error);
        return;
    }
    m_status->setText(tr("Print-ready PDF saved."));
}

bool PrintDialog::saveToPdf(const QString &path, QString *error)
{
    return PrintService::printToPdf(m_document, options(), path, error);
}

}  // namespace df
