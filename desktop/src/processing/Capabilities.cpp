#include "processing/Capabilities.h"

#include <QCoreApplication>
#include <QStandardPaths>

#include "processing/ProcessRunner.h"

namespace df {
namespace {

struct ToolDefinition
{
    const char *id;
    const char *name;
    const char *purpose;
    const char *installHint;
    const char *versionArgument;
    bool required;
};

const ToolDefinition kTools[] = {
    {"qpdf", QT_TRANSLATE_NOOP("Capabilities", "qpdf"),
     QT_TRANSLATE_NOOP("Capabilities", "PDF structure, split, merge, rotation, encryption"),
     QT_TRANSLATE_NOOP("Capabilities", "Install the qpdf package"), "--version", true},
    {"pdfinfo", QT_TRANSLATE_NOOP("Capabilities", "Poppler PDF information"),
     QT_TRANSLATE_NOOP("Capabilities", "Page counts, page boxes and metadata inspection"),
     QT_TRANSLATE_NOOP("Capabilities", "Install the poppler-utils package"), "-v", false},
    {"pdftoppm", QT_TRANSLATE_NOOP("Capabilities", "Poppler PDF renderer"),
     QT_TRANSLATE_NOOP("Capabilities", "PDF pages to PNG or JPEG images"),
     QT_TRANSLATE_NOOP("Capabilities", "Install the poppler-utils package"), "-v", false},
    {"pdftotext", QT_TRANSLATE_NOOP("Capabilities", "Poppler text extraction"),
     QT_TRANSLATE_NOOP("Capabilities", "Extract the PDF text layer"),
     QT_TRANSLATE_NOOP("Capabilities", "Install the poppler-utils package"), "-v", false},
    {"gs", QT_TRANSLATE_NOOP("Capabilities", "Ghostscript"),
     QT_TRANSLATE_NOOP("Capabilities", "Image-downsampling compression and PDF/A conversion"),
     QT_TRANSLATE_NOOP("Capabilities", "Install the ghostscript package"), "--version", false},
    {"soffice", QT_TRANSLATE_NOOP("Capabilities", "LibreOffice"),
     QT_TRANSLATE_NOOP("Capabilities", "Office document conversion and PDF reconstruction"),
     QT_TRANSLATE_NOOP("Capabilities", "Install LibreOffice"), "--version", false},
    {"tesseract", QT_TRANSLATE_NOOP("Capabilities", "Tesseract OCR"),
     QT_TRANSLATE_NOOP("Capabilities", "Local optical character recognition"),
     QT_TRANSLATE_NOOP("Capabilities", "Install tesseract-ocr and language data"), "--version", false},
    {"ocrmypdf", QT_TRANSLATE_NOOP("Capabilities", "OCRmyPDF"),
     QT_TRANSLATE_NOOP("Capabilities", "Searchable PDF generation with cleanup options"),
     QT_TRANSLATE_NOOP("Capabilities", "Install ocrmypdf in a project environment"), "--version", false},
    {"python3", QT_TRANSLATE_NOOP("Capabilities", "Python 3"),
     QT_TRANSLATE_NOOP("Capabilities", "Verified document helper scripts"),
     QT_TRANSLATE_NOOP("Capabilities", "Install Python 3"), "--version", false},
    {"java", QT_TRANSLATE_NOOP("Capabilities", "Java runtime"),
     QT_TRANSLATE_NOOP("Capabilities", "veraPDF conformance validation"),
     QT_TRANSLATE_NOOP("Capabilities", "Install a Java 11 or newer runtime"), "-version", false},
    {"verapdf", QT_TRANSLATE_NOOP("Capabilities", "veraPDF"),
     QT_TRANSLATE_NOOP("Capabilities", "Independent PDF/A conformance validation"),
     QT_TRANSLATE_NOOP("Capabilities", "Install veraPDF"), "--version", false},
    {"img2pdf", QT_TRANSLATE_NOOP("Capabilities", "img2pdf"),
     QT_TRANSLATE_NOOP("Capabilities", "Lossless image to PDF conversion"),
     QT_TRANSLATE_NOOP("Capabilities", "Install img2pdf in a project environment"), "--version", false},
};

QString firstLine(const QString &text)
{
    const QString trimmed = text.trimmed();
    const qsizetype newline = trimmed.indexOf(QLatin1Char('\n'));
    return (newline >= 0 ? trimmed.left(newline) : trimmed).trimmed().left(160);
}

}  // namespace

Capabilities Capabilities::detect()
{
    Capabilities capabilities;
    for (const ToolDefinition &definition : kTools) {
        Capability capability;
        capability.id = QString::fromLatin1(definition.id);
        capability.name = QCoreApplication::translate("Capabilities", definition.name);
        capability.purpose = QCoreApplication::translate("Capabilities", definition.purpose);
        capability.installHint =
            QCoreApplication::translate("Capabilities", definition.installHint);
        capability.required = definition.required;
        capability.path =
            QStandardPaths::findExecutable(QString::fromLatin1(definition.id));
        capability.available = !capability.path.isEmpty();
        capabilities.m_tools.append(capability);
    }
    return capabilities;
}

bool Capabilities::available(const QString &id) const
{
    const Capability *capability = find(id);
    return capability && capability->available;
}

QString Capabilities::path(const QString &id) const
{
    const Capability *capability = find(id);
    return capability ? capability->path : QString();
}

QString Capabilities::version(const QString &id) const
{
    const Capability *capability = find(id);
    return capability ? capability->version : QString();
}

Capability *Capabilities::find(const QString &id)
{
    for (Capability &capability : m_tools)
        if (capability.id == id)
            return &capability;
    return nullptr;
}

const Capability *Capabilities::find(const QString &id) const
{
    for (const Capability &capability : m_tools)
        if (capability.id == id)
            return &capability;
    return nullptr;
}

void Capabilities::probeVersions(int timeoutMs)
{
    for (Capability &capability : m_tools) {
        if (!capability.available || !capability.version.isEmpty())
            continue;
        ProcessSpec spec;
        spec.program = capability.path;
        spec.timeoutMs = timeoutMs;
        spec.maxOutputBytes = 4096;
        if (capability.id == QLatin1String("pdfinfo") ||
            capability.id == QLatin1String("pdftoppm") ||
            capability.id == QLatin1String("pdftotext")) {
            spec.arguments = {QStringLiteral("-v")};
        } else if (capability.id == QLatin1String("java")) {
            spec.arguments = {QStringLiteral("-version")};
        } else {
            spec.arguments = {QStringLiteral("--version")};
        }
        const ProcessResult result = runProcess(spec);
        QString text = firstLine(result.standardOutput);
        if (text.isEmpty())
            text = firstLine(result.standardError);
        capability.version = text;
    }
}

QString Capabilities::summary() const
{
    int available = 0;
    for (const Capability &capability : m_tools)
        if (capability.available)
            ++available;
    return QStringLiteral("%1 / %2").arg(available).arg(int(m_tools.size()));
}

}  // namespace df
