#include "ui/DocumentToolsDialog.h"

#include <algorithm>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

#include "core/AppPaths.h"
#include "core/Settings.h"
#include "processing/JobManager.h"
#include "processing/Operation.h"
#include "ui/FormDialog.h"
#include "ui/PdfaValidationDialog.h"

namespace df {

DocumentToolsDialog::DocumentToolsDialog(JobManager *jobs,
                                         const QString &currentSource,
                                         const QString &defaultOutputDir,
                                         int pageCount, QWidget *parent)
    : QDialog(parent),
      m_jobs(jobs),
      m_source(currentSource),
      m_outputDir(defaultOutputDir),
      m_pageCount(pageCount)
{
    setWindowTitle(tr("Document tools"));
    resize(860, 690);
    buildUi();
    if (m_jobs) {
        connect(m_jobs, &JobManager::jobFinished, this, [this](quint64 id) {
            if (!m_pending.remove(id))
                return;
            const JobInfo info = m_jobs->job(id);
            if (info.state == JobState::Succeeded) {
                setStatus(tr("Completed: %1 file(s)").arg(info.outputs.size()));
                QStringList pdfs;
                for (const QString &path : info.outputs) {
                    if (path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
                        pdfs.append(path);
                }
                if (!pdfs.isEmpty())
                    emit openOutputRequested(pdfs.front());
                emit outputsReady(info.outputs);
            } else if (info.state == JobState::Failed) {
                setStatus(info.message.isEmpty() ? tr("The operation failed")
                                                 : info.message);
                QMessageBox::warning(this, tr("Operation failed"), info.message);
            } else if (info.state == JobState::Canceled) {
                setStatus(tr("Canceled"));
            }
        });
    }
}

int DocumentToolsDialog::tabCount() const
{
    return m_tabs ? m_tabs->count() : 0;
}

void DocumentToolsDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("DocumentToolsTabs"));
    m_tabs->addTab(buildOcrTab(), tr("OCR"));
    m_tabs->addTab(buildConvertTab(), tr("Convert"));
    m_tabs->addTab(buildTablesTab(), tr("Tables"));
    m_tabs->addTab(buildCompareTab(), tr("Compare"));
    m_tabs->addTab(buildRedactTab(), tr("Redact"));
    m_tabs->addTab(buildUtilitiesTab(), tr("Utilities"));
    layout->addWidget(m_tabs, 1);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("DocumentToolsStatus"));
    m_status->setProperty("role", "muted");
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

QWidget *DocumentToolsDialog::buildOcrTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QFormLayout(page);
    auto *languages = new QHBoxLayout;
    m_ocrEnglish = new QCheckBox(tr("English"), page);
    m_ocrEnglish->setObjectName(QStringLiteral("OcrEnglish"));
    m_ocrEnglish->setChecked(true);
    m_ocrRomanian = new QCheckBox(tr("Romanian"), page);
    m_ocrRomanian->setObjectName(QStringLiteral("OcrRomanian"));
    languages->addWidget(m_ocrEnglish);
    languages->addWidget(m_ocrRomanian);
    m_ocrExtraLanguages = new QLineEdit(page);
    m_ocrExtraLanguages->setPlaceholderText(tr("Additional languages, e.g. deu"));
    languages->addWidget(m_ocrExtraLanguages, 1);
    layout->addRow(tr("Languages"), languages);
    m_ocrMode = new QComboBox(page);
    m_ocrMode->addItem(tr("Skip pages with text"), QStringLiteral("skip"));
    m_ocrMode->addItem(tr("Redo existing OCR"), QStringLiteral("redo"));
    m_ocrMode->addItem(tr("Force OCR (rasterizes text pages)"), QStringLiteral("force"));
    layout->addRow(tr("Mode"), m_ocrMode);
    m_ocrDeskew = new QCheckBox(tr("Deskew pages"), page);
    m_ocrDeskew->setChecked(true);
    m_ocrRotate = new QCheckBox(tr("Correct page rotation"), page);
    m_ocrRotate->setChecked(true);
    m_ocrSidecar = new QCheckBox(tr("Also export a text sidecar"), page);
    layout->addRow(m_ocrDeskew);
    layout->addRow(m_ocrRotate);
    layout->addRow(m_ocrSidecar);
    auto *run = new QPushButton(tr("Run OCR…"), page);
    run->setProperty("accent", true);
    layout->addRow(run);
    auto *hint = new QLabel(
        tr("OCR adds a searchable text layer. Force OCR rasterizes pages and "
           "may reduce quality; use it only when needed."), page);
    hint->setWordWrap(true);
    layout->addRow(hint);
    connect(run, &QPushButton::clicked, this, [this] {
        QStringList languages;
        if (m_ocrEnglish->isChecked())
            languages.append(QStringLiteral("eng"));
        if (m_ocrRomanian->isChecked())
            languages.append(QStringLiteral("ron"));
        for (const QString &extra :
             m_ocrExtraLanguages->text().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString language = extra.trimmed();
            if (!language.isEmpty() && !languages.contains(language))
                languages.append(language);
        }
        if (languages.isEmpty()) {
            QMessageBox::information(this, tr("OCR"), tr("Select a language."));
            return;
        }
        const QString output = chooseFile(tr("Save searchable PDF"),
                                          QStringLiteral("-ocr.pdf"),
                                          tr("PDF documents (*.pdf)"));
        if (output.isEmpty())
            return;
        QJsonObject plan;
        plan.insert(QStringLiteral("input"), m_source);
        plan.insert(QStringLiteral("languages"), languages.join(QLatin1Char('+')));
        plan.insert(QStringLiteral("mode"), m_ocrMode->currentData().toString());
        plan.insert(QStringLiteral("deskew"), m_ocrDeskew->isChecked());
        plan.insert(QStringLiteral("rotate"), m_ocrRotate->isChecked());
        if (m_ocrSidecar->isChecked()) {
            const QString sidecar = QFileInfo(output).absolutePath() +
                                    QLatin1Char('/') +
                                    QFileInfo(output).completeBaseName() + QStringLiteral(".txt");
            plan.insert(QStringLiteral("sidecar"), sidecar);
        }
        submitOperation(tr("OCR searchable PDF"), QStringLiteral("ocr.py"), {}, plan,
               {m_source}, QFileInfo(output).fileName(),
               QFileInfo(output).absolutePath());
    });
    return page;
}

QWidget *DocumentToolsDialog::buildConvertTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    auto *officeGroup = new QGroupBox(tr("Office document to PDF"), page);
    auto *officeLayout = new QVBoxLayout(officeGroup);
    auto *officeRow = new QHBoxLayout;
    m_officePath = new QLabel(tr("No file selected"), officeGroup);
    m_officePath->setObjectName(QStringLiteral("OfficePath"));
    auto *browse = new QPushButton(tr("Choose…"), officeGroup);
    auto *convertOffice = new QPushButton(tr("Convert to PDF…"), officeGroup);
    officeRow->addWidget(m_officePath, 1);
    officeRow->addWidget(browse);
    officeRow->addWidget(convertOffice);
    officeLayout->addLayout(officeRow);
    layout->addWidget(officeGroup);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Choose an Office document"), Settings::lastDirectory(),
            tr("Office documents (*.docx *.doc *.odt *.rtf *.xlsx *.xls *.ods "
               "*.pptx *.ppt *.odp)"));
        if (path.isEmpty())
            return;
        m_officePath->setText(path);
        m_officePath->setToolTip(path);
        Settings::setLastDirectory(QFileInfo(path).absolutePath());
    });
    connect(convertOffice, &QPushButton::clicked, this, [this] {
        const QString input = m_officePath->toolTip();
        if (input.isEmpty()) {
            QMessageBox::information(this, tr("Office conversion"),
                                     tr("Choose a document first."));
            return;
        }
        const QString output = chooseFile(tr("Save PDF"),
                                          QStringLiteral(".pdf"),
                                          tr("PDF documents (*.pdf)"));
        if (output.isEmpty())
            return;
        QJsonObject plan;
        plan.insert(QStringLiteral("input"), input);
        submitOperation(tr("Office to PDF"), QStringLiteral("office_to_pdf.py"), {},
               plan, {input}, QFileInfo(output).fileName(),
               QFileInfo(output).absolutePath());
    });

    auto *docxGroup = new QGroupBox(tr("PDF to editable DOCX"), page);
    auto *docxLayout = new QFormLayout(docxGroup);
    m_docxMode = new QComboBox(docxGroup);
    m_docxMode->addItem(tr("Text-first"), QStringLiteral("text"));
    m_docxMode->addItem(tr("Best-effort layout"), QStringLiteral("layout"));
    m_docxMode->addItem(tr("OCR-assisted text"), QStringLiteral("ocr"));
    m_docxPages = new QLineEdit(docxGroup);
    m_docxPages->setPlaceholderText(tr("All pages, or e.g. 1-3,5"));
    docxLayout->addRow(tr("Mode"), m_docxMode);
    docxLayout->addRow(tr("Pages"), m_docxPages);
    auto *docxRun = new QPushButton(tr("Create DOCX…"), docxGroup);
    docxLayout->addRow(docxRun);
    layout->addWidget(docxGroup);
    connect(docxRun, &QPushButton::clicked, this, [this] {
        const QString output = chooseFile(tr("Save DOCX"),
                                          QStringLiteral(".docx"),
                                          tr("Word documents (*.docx)"));
        if (output.isEmpty())
            return;
        QJsonObject plan;
        plan.insert(QStringLiteral("input"), m_source);
        plan.insert(QStringLiteral("mode"), m_docxMode->currentData().toString());
        plan.insert(QStringLiteral("pages"), m_docxPages->text());
        submitOperation(tr("PDF to DOCX"), QStringLiteral("run_web_tool.py"),
               {QStringLiteral("pdf_to_docx.py")}, plan, {m_source},
               QFileInfo(output).fileName(), QFileInfo(output).absolutePath());
    });

    auto *pdfaGroup = new QGroupBox(tr("PDF/A conversion"), page);
    auto *pdfaLayout = new QFormLayout(pdfaGroup);
    m_pdfaProfile = new QComboBox(pdfaGroup);
    m_pdfaProfile->addItem(QStringLiteral("PDF/A-1b"), QStringLiteral("1b"));
    m_pdfaProfile->addItem(QStringLiteral("PDF/A-2b"), QStringLiteral("2b"));
    m_pdfaProfile->addItem(QStringLiteral("PDF/A-3b"), QStringLiteral("3b"));
    pdfaLayout->addRow(tr("Profile"), m_pdfaProfile);
    auto *pdfaRun = new QPushButton(tr("Convert to PDF/A…"), pdfaGroup);
    pdfaLayout->addRow(pdfaRun);
    auto *pdfaValidate = new QPushButton(tr("Validate existing PDF/A…"), pdfaGroup);
    pdfaLayout->addRow(pdfaValidate);
    auto *hint = new QLabel(
        tr("A successful conversion is not a compliance claim. veraPDF "
           "validation is reported separately when available."), pdfaGroup);
    hint->setWordWrap(true);
    pdfaLayout->addRow(hint);
    layout->addWidget(pdfaGroup);
    connect(pdfaValidate, &QPushButton::clicked, this, [this] {
        PdfaValidationDialog dialog(m_jobs, m_source, this);
        dialog.setProfile(m_pdfaProfile->currentData().toString());
        dialog.exec();
    });
    connect(pdfaRun, &QPushButton::clicked, this, [this] {
        const QString output = chooseFile(tr("Save PDF/A"), QStringLiteral("-pdfa.pdf"),
                                          tr("PDF documents (*.pdf)"));
        if (output.isEmpty())
            return;
        QJsonObject plan;
        plan.insert(QStringLiteral("input"), m_source);
        plan.insert(QStringLiteral("profile"), m_pdfaProfile->currentData().toString());
        plan.insert(QStringLiteral("report"),
                    QFileInfo(output).absolutePath() + QLatin1Char('/') +
                        QFileInfo(output).completeBaseName() + QStringLiteral("-pdfa-report.txt"));
        submitOperation(tr("PDF/A conversion"), QStringLiteral("run_web_tool.py"),
               {QStringLiteral("pdfa.py")}, plan, {m_source},
               QFileInfo(output).fileName(), QFileInfo(output).absolutePath());
    });
    layout->addStretch();
    return page;
}

QWidget *DocumentToolsDialog::buildTablesTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QFormLayout(page);
    m_tablePages = new QLineEdit(page);
    m_tablePages->setText(QStringLiteral("1-z"));
    m_tableFormat = new QComboBox(page);
    m_tableFormat->addItem(QStringLiteral("CSV"), QStringLiteral("csv"));
    m_tableFormat->addItem(QStringLiteral("XLSX"), QStringLiteral("xlsx"));
    m_tableMinRows = new QSpinBox(page);
    m_tableMinRows->setRange(2, 50);
    m_tableMinRows->setValue(2);
    layout->addRow(tr("Pages"), m_tablePages);
    layout->addRow(tr("Format"), m_tableFormat);
    layout->addRow(tr("Minimum rows"), m_tableMinRows);
    auto *run = new QPushButton(tr("Extract tables…"), page);
    layout->addRow(run);
    auto *hint = new QLabel(
        tr("Tables are detected conservatively from aligned text. Scanned "
           "pages require OCR first; ambiguous layouts are not invented."), page);
    hint->setWordWrap(true);
    layout->addRow(hint);
    connect(run, &QPushButton::clicked, this, [this] {
        const QString directory = chooseDirectory(tr("Choose output folder"));
        if (directory.isEmpty())
            return;
        QJsonObject plan;
        plan.insert(QStringLiteral("input"), m_source);
        plan.insert(QStringLiteral("pages"), m_tablePages->text());
        plan.insert(QStringLiteral("format"), m_tableFormat->currentData().toString());
        plan.insert(QStringLiteral("min_rows"), m_tableMinRows->value());
        plan.insert(QStringLiteral("min_columns"), 2);
        submitOperation(tr("Table extraction"), QStringLiteral("run_web_tool.py"),
               {QStringLiteral("tables.py")}, plan, {m_source},
               QStringLiteral("tables.") + m_tableFormat->currentData().toString(),
               directory);
    });
    return page;
}

QWidget *DocumentToolsDialog::buildCompareTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QFormLayout(page);
    m_compareRight = new QLineEdit(page);
    auto *browse = new QPushButton(tr("Choose…"), page);
    auto *rightRow = new QHBoxLayout;
    rightRow->addWidget(m_compareRight, 1);
    rightRow->addWidget(browse);
    m_compareMode = new QComboBox(page);
    m_compareMode->addItem(tr("Text comparison"), QStringLiteral("text"));
    m_compareMode->addItem(tr("Visual comparison"), QStringLiteral("visual"));
    layout->addRow(tr("Left document"), new QLabel(m_source, page));
    layout->addRow(tr("Right document"), rightRow);
    layout->addRow(tr("Mode"), m_compareMode);
    auto *run = new QPushButton(tr("Compare…"), page);
    layout->addRow(run);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Choose comparison document"), Settings::lastDirectory(),
            tr("PDF documents (*.pdf)"));
        if (!path.isEmpty())
            m_compareRight->setText(path);
    });
    connect(run, &QPushButton::clicked, this, [this] {
        const QString right = m_compareRight->text().trimmed();
        if (right.isEmpty() || !QFileInfo::exists(right)) {
            QMessageBox::information(this, tr("Compare"),
                                     tr("Choose a second PDF first."));
            return;
        }
        const QString directory = chooseDirectory(tr("Choose report folder"));
        if (directory.isEmpty())
            return;
        const bool visual = m_compareMode->currentData().toString() ==
                            QLatin1String("visual");
        QJsonObject plan;
        plan.insert(QStringLiteral("left_pdf"), m_source);
        plan.insert(QStringLiteral("right_pdf"), right);
        plan.insert(QStringLiteral("json_output"), directory + QStringLiteral("/comparison.json"));
        plan.insert(QStringLiteral("html_output"), directory + QStringLiteral("/comparison.html"));
        if (visual)
            plan.insert(QStringLiteral("tolerance"), 3);
        if (visual) {
            submitOperation(tr("Visual comparison"),
                            QStringLiteral("run_web_tool.py"),
                            {QStringLiteral("visualdiff.py")}, plan,
                            {m_source, right}, QStringLiteral("comparison.json"),
                            directory);
        } else {
            submitOperation(tr("Text comparison"),
                            QStringLiteral("compare_text.py"), {}, plan,
                            {m_source, right}, QStringLiteral("comparison.json"),
                            directory);
        }
    });
    return page;
}

QWidget *DocumentToolsDialog::buildRedactTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QFormLayout(page);
    m_redactPages = new QLineEdit(QStringLiteral("1-z"), page);
    m_redactTerms = new QLineEdit(page);
    m_redactTerms->setPlaceholderText(tr("Terms that must be absent after redaction"));
    m_redactX = new QSpinBox(page);
    m_redactY = new QSpinBox(page);
    m_redactWidth = new QSpinBox(page);
    m_redactHeight = new QSpinBox(page);
    for (QSpinBox *spin : {m_redactX, m_redactY, m_redactWidth, m_redactHeight})
        spin->setRange(0, 100);
    m_redactX->setValue(5);
    m_redactY->setValue(5);
    m_redactWidth->setValue(90);
    m_redactHeight->setValue(15);
    auto *region = new QHBoxLayout;
    region->addWidget(new QLabel(tr("X %"), page));
    region->addWidget(m_redactX);
    region->addWidget(new QLabel(tr("Y %"), page));
    region->addWidget(m_redactY);
    region->addWidget(new QLabel(tr("W %"), page));
    region->addWidget(m_redactWidth);
    region->addWidget(new QLabel(tr("H %"), page));
    region->addWidget(m_redactHeight);
    layout->addRow(tr("Pages"), m_redactPages);
    layout->addRow(tr("Verification terms"), m_redactTerms);
    layout->addRow(tr("Region"), region);
    auto *run = new QPushButton(tr("Apply redaction…"), page);
    layout->addRow(run);
    auto *hint = new QLabel(
        tr("Selected pages are rasterized and their original text and "
           "annotations are replaced. Pixels outside the selected regions "
           "remain visible. Other pages can still contain text, annotations, "
           "attachments and hidden content. Document-level structures are "
           "discarded when the PDF is rebuilt. Use Sanitize copy for "
           "document-wide cleanup."), page);
    hint->setWordWrap(true);
    layout->addRow(hint);
    connect(run, &QPushButton::clicked, this, [this] {
        QStringList pages;
        for (const QString &token : m_redactPages->text().split(QLatin1Char(','), Qt::SkipEmptyParts))
            pages.append(token.trimmed());
        if (pages.isEmpty())
            return;
        const QString output = chooseFile(tr("Save redacted PDF"),
                                          QStringLiteral("-redacted.pdf"),
                                          tr("PDF documents (*.pdf)"));
        if (output.isEmpty())
            return;
        QJsonArray pageArray;
        const int pageCount = m_pageCount;
        QList<int> selected;
        for (const QString &token : pages) {
            const QStringList range = token.split(QLatin1Char('-'));
            if (range.size() == 2) {
                int first = range[0] == QLatin1String("z") ? pageCount : range[0].toInt();
                int last = range[1] == QLatin1String("z") ? pageCount : range[1].toInt();
                for (int page = std::max(1, first); page <= std::min(pageCount, last); ++page)
                    selected.append(page);
            } else if (!token.isEmpty()) {
                const int page = token == QLatin1String("z") ? pageCount : token.toInt();
                if (page >= 1 && page <= pageCount)
                    selected.append(page);
            }
        }
        for (int page : selected) {
            pageArray.append(QJsonObject{
                {QStringLiteral("page"), page},
                {QStringLiteral("rects"),
                 QJsonArray{QJsonObject{
                     {QStringLiteral("x"), m_redactX->value() / 100.0},
                     {QStringLiteral("y"), m_redactY->value() / 100.0},
                     {QStringLiteral("w"), m_redactWidth->value() / 100.0},
                     {QStringLiteral("h"), m_redactHeight->value() / 100.0}}}}});
        }
        QJsonObject plan;
        plan.insert(QStringLiteral("input"), m_source);
        plan.insert(QStringLiteral("pages"), pageArray);
        QStringList terms;
        for (const QString &term :
             m_redactTerms->text().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString trimmedTerm = term.trimmed();
            if (!trimmedTerm.isEmpty())
                terms.append(trimmedTerm);
        }
        plan.insert(QStringLiteral("terms"), QJsonArray::fromStringList(terms));
        plan.insert(QStringLiteral("dpi"), 200);
        submitOperation(tr("PDF redaction"), QStringLiteral("run_web_tool.py"),
               {QStringLiteral("redact.py")}, plan, {m_source},
               QFileInfo(output).fileName(), QFileInfo(output).absolutePath());
    });
    return page;
}

QWidget *DocumentToolsDialog::buildUtilitiesTab()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    auto *impose = new QGroupBox(tr("N-up / booklet"), page);
    auto *imposeLayout = new QFormLayout(impose);
    m_imposeMode = new QComboBox(impose);
    m_imposeMode->addItem(tr("N-up"), QStringLiteral("nup"));
    m_imposeMode->addItem(tr("Booklet"), QStringLiteral("booklet"));
    m_imposeColumns = new QSpinBox(impose);
    m_imposeColumns->setRange(1, 6);
    m_imposeColumns->setValue(2);
    m_imposeRows = new QSpinBox(impose);
    m_imposeRows->setRange(1, 6);
    m_imposeRows->setValue(2);
    imposeLayout->addRow(tr("Mode"), m_imposeMode);
    imposeLayout->addRow(tr("Columns"), m_imposeColumns);
    imposeLayout->addRow(tr("Rows"), m_imposeRows);
    auto *imposeRun = new QPushButton(tr("Create imposition…"), impose);
    imposeLayout->addRow(imposeRun);
    layout->addWidget(impose);
    connect(imposeRun, &QPushButton::clicked, this, [this] {
        const QString output = chooseFile(tr("Save imposition"),
                                          QStringLiteral("-imposed.pdf"),
                                          tr("PDF documents (*.pdf)"));
        if (output.isEmpty())
            return;
        QJsonObject plan;
        plan.insert(QStringLiteral("input"), m_source);
        plan.insert(QStringLiteral("mode"), m_imposeMode->currentData().toString());
        plan.insert(QStringLiteral("cols"), m_imposeColumns->value());
        plan.insert(QStringLiteral("rows"), m_imposeRows->value());
        plan.insert(QStringLiteral("page_size"), QStringLiteral("a4"));
        plan.insert(QStringLiteral("margin_mm"), 8);
        plan.insert(QStringLiteral("gap_mm"), 6);
        submitOperation(tr("N-up imposition"), QStringLiteral("run_web_tool.py"),
                        {QStringLiteral("impose.py")}, plan, {m_source},
                        QFileInfo(output).fileName(),
                        QFileInfo(output).absolutePath());
    });

    auto *secure = new QGroupBox(tr("Protection"), page);
    auto *secureLayout = new QFormLayout(secure);
    m_secureMode = new QComboBox(secure);
    m_secureMode->addItem(tr("Encrypt"), QStringLiteral("encrypt"));
    m_secureMode->addItem(tr("Decrypt"), QStringLiteral("decrypt"));
    m_secureMode->addItem(tr("Sanitize copy"), QStringLiteral("sanitize"));
    m_secureUserPassword = new QLineEdit(secure);
    m_secureUserPassword->setEchoMode(QLineEdit::Password);
    m_secureOwnerPassword = new QLineEdit(secure);
    m_secureOwnerPassword->setEchoMode(QLineEdit::Password);
    secureLayout->addRow(tr("Mode"), m_secureMode);
    secureLayout->addRow(tr("User password"), m_secureUserPassword);
    secureLayout->addRow(tr("Owner password"), m_secureOwnerPassword);
    auto *secureHint = new QLabel(
        tr("Sanitize removes metadata, JavaScript actions, embedded files, "
           "names, permissions, outlines and form structures from a copy. "
           "Decryption requires the current document password."), secure);
    secureHint->setWordWrap(true);
    secureLayout->addRow(secureHint);
    auto *secureRun = new QPushButton(tr("Apply protection…"), secure);
    secureLayout->addRow(secureRun);
    layout->addWidget(secure);
    connect(secureRun, &QPushButton::clicked, this, [this] {
        const QString mode = m_secureMode->currentData().toString();
        const QString output = chooseFile(
            mode == QLatin1String("sanitize") ? tr("Save sanitized PDF")
                                               : tr("Save protected PDF"),
            mode == QLatin1String("sanitize") ? QStringLiteral("-sanitized.pdf")
                                               : QStringLiteral("-protected.pdf"),
            tr("PDF documents (*.pdf)"));
        if (output.isEmpty())
            return;
        QJsonObject plan;
        plan.insert(QStringLiteral("input"), m_source);
        if (mode == QLatin1String("sanitize")) {
            plan.insert(QStringLiteral("remove_forms"), true);
            plan.insert(QStringLiteral("remove_annotations"), false);
            submitOperation(tr("PDF sanitization"), QStringLiteral("run_web_tool.py"),
                            {QStringLiteral("secure.py"), mode}, plan, {m_source},
                            QFileInfo(output).fileName(),
                            QFileInfo(output).absolutePath());
            return;
        }
        if (mode == QLatin1String("encrypt")) {
            if (m_secureUserPassword->text().isEmpty()) {
                QMessageBox::information(this, tr("Protection"),
                                         tr("Enter a user password."));
                return;
            }
            plan.insert(QStringLiteral("user_password"), m_secureUserPassword->text());
            plan.insert(QStringLiteral("owner_password"),
                        m_secureOwnerPassword->text().isEmpty()
                            ? m_secureUserPassword->text()
                            : m_secureOwnerPassword->text());
            plan.insert(QStringLiteral("allow_copy"), false);
            plan.insert(QStringLiteral("allow_print"), true);
        } else {
            plan.insert(QStringLiteral("password"), m_secureUserPassword->text());
        }
        submitOperation(mode == QLatin1String("encrypt")
                            ? tr("PDF encryption")
                            : tr("PDF decryption"),
                        QStringLiteral("run_web_tool.py"),
                        {QStringLiteral("secure.py"), mode}, plan, {m_source},
                        QFileInfo(output).fileName(),
                        QFileInfo(output).absolutePath());
    });

    auto *attachments = new QGroupBox(tr("Attachments"), page);
    auto *attachmentLayout = new QHBoxLayout(attachments);
    auto *attachmentRun = new QPushButton(tr("Extract attachments…"), attachments);
    attachmentLayout->addWidget(attachmentRun);
    attachmentLayout->addStretch();
    layout->addWidget(attachments);
    connect(attachmentRun, &QPushButton::clicked, this, [this] {
        const QString directory = chooseDirectory(tr("Choose attachment folder"));
        if (directory.isEmpty())
            return;
        QJsonObject plan;
        plan.insert(QStringLiteral("input"), m_source);
        submitOperation(tr("Attachment extraction"),
                        QStringLiteral("run_web_tool.py"),
                        {QStringLiteral("attachments.py")}, plan, {m_source},
                        QStringLiteral("attachments.txt"), directory);
    });
    layout->addStretch();
    return page;
}

QString DocumentToolsDialog::suggestedName(const QString &suffix) const
{
    const QFileInfo info(m_source);
    return info.dir().filePath(info.completeBaseName() + suffix);
}

QString DocumentToolsDialog::chooseFile(const QString &title,
                                        const QString &suffix,
                                        const QString &filter)
{
    const QString path = QFileDialog::getSaveFileName(
        this, title, suggestedName(suffix), filter);
    if (path.isEmpty())
        return {};
    if (QFileInfo::exists(path)) {
        QMessageBox::warning(this, tr("File already exists"),
                             tr("DocForge does not overwrite documents. Choose a new name."));
        return {};
    }
    return path;
}

QString DocumentToolsDialog::chooseDirectory(const QString &title)
{
    const QString path = QFileDialog::getExistingDirectory(
        this, title, m_outputDir);
    if (!path.isEmpty())
        m_outputDir = path;
    return path;
}

void DocumentToolsDialog::setStatus(const QString &text)
{
    if (m_status)
        m_status->setText(text);
}

quint64 DocumentToolsDialog::submitOperation(const QString &title,
                                             const QString &helper,
                                             const QStringList &helperArguments,
                                             const QJsonObject &plan,
                                             const QStringList &inputs,
                                             const QString &outputName,
                                             const QString &outputDir,
                                             const QString &validationPassword)
{
    if (!m_jobs) {
        setStatus(tr("The job manager is unavailable."));
        return 0;
    }
    Operation operation;
    operation.kind = OperationKind::DocumentTool;
    operation.title = title;
    DocumentToolOptions options;
    options.helper = helper;
    options.helperArguments = helperArguments;
    options.planJson = QString::fromUtf8(
        QJsonDocument(plan).toJson(QJsonDocument::Compact));
    options.outputName = outputName;
    options.validationPassword = validationPassword;
    operation.options = options;
    const quint64 id = m_jobs->submit(operation, inputs, outputDir,
                                      QFileInfo(outputName).completeBaseName());
    if (id == 0) {
        setStatus(tr("Wait for the current jobs to finish."));
        return 0;
    }
    m_pending.insert(id);
    setStatus(tr("Running %1 in the background…").arg(title));
    return id;
}

}  // namespace df
