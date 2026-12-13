#include "processing/Operation.h"

#include <QCoreApplication>

namespace df {

QString operationKindId(OperationKind kind)
{
    switch (kind) {
    case OperationKind::Merge:
        return QStringLiteral("merge");
    case OperationKind::Split:
        return QStringLiteral("split");
    case OperationKind::ExtractPages:
        return QStringLiteral("extract_pages");
    case OperationKind::RemovePages:
        return QStringLiteral("remove_pages");
    case OperationKind::ReorderPages:
        return QStringLiteral("reorder_pages");
    case OperationKind::RotatePages:
        return QStringLiteral("rotate_pages");
    case OperationKind::ReversePages:
        return QStringLiteral("reverse_pages");
    case OperationKind::OddEven:
        return QStringLiteral("odd_even");
    case OperationKind::InsertBlank:
        return QStringLiteral("insert_blank");
    case OperationKind::Compress:
        return QStringLiteral("compress");
    case OperationKind::PdfToText:
        return QStringLiteral("pdf_to_text");
    case OperationKind::PdfToImages:
        return QStringLiteral("pdf_to_images");
    case OperationKind::ImagesToPdf:
        return QStringLiteral("images_to_pdf");
    case OperationKind::MetadataEdit:
        return QStringLiteral("metadata_edit");
    case OperationKind::MetadataStrip:
        return QStringLiteral("metadata_strip");
    case OperationKind::Repair:
        return QStringLiteral("repair_pdf");
    case OperationKind::Linearize:
        return QStringLiteral("linearize_pdf");
    case OperationKind::EditorExport:
        return QStringLiteral("editor_export");
    case OperationKind::OrganizePlan:
        return QStringLiteral("organize_plan");
    case OperationKind::Annotate:
        return QStringLiteral("annotate");
    case OperationKind::DocumentTool:
        return QStringLiteral("document_tool");
    }
    return QStringLiteral("unknown");
}

QString operationTitle(OperationKind kind)
{
    switch (kind) {
    case OperationKind::Merge:
        return QCoreApplication::translate("Operation", "Merge PDFs");
    case OperationKind::Split:
        return QCoreApplication::translate("Operation", "Split PDF");
    case OperationKind::ExtractPages:
        return QCoreApplication::translate("Operation", "Extract pages");
    case OperationKind::RemovePages:
        return QCoreApplication::translate("Operation", "Remove pages");
    case OperationKind::ReorderPages:
        return QCoreApplication::translate("Operation", "Reorder pages");
    case OperationKind::RotatePages:
        return QCoreApplication::translate("Operation", "Rotate pages");
    case OperationKind::ReversePages:
        return QCoreApplication::translate("Operation", "Reverse page order");
    case OperationKind::OddEven:
        return QCoreApplication::translate("Operation", "Separate odd and even pages");
    case OperationKind::InsertBlank:
        return QCoreApplication::translate("Operation", "Insert blank pages");
    case OperationKind::Compress:
        return QCoreApplication::translate("Operation", "Compress PDF");
    case OperationKind::PdfToText:
        return QCoreApplication::translate("Operation", "Extract PDF text");
    case OperationKind::PdfToImages:
        return QCoreApplication::translate("Operation", "Convert pages to images");
    case OperationKind::ImagesToPdf:
        return QCoreApplication::translate("Operation", "Convert images to PDF");
    case OperationKind::MetadataEdit:
        return QCoreApplication::translate("Operation", "Edit metadata");
    case OperationKind::MetadataStrip:
        return QCoreApplication::translate("Operation", "Remove metadata");
    case OperationKind::Repair:
        return QCoreApplication::translate("Operation", "Repair PDF");
    case OperationKind::Linearize:
        return QCoreApplication::translate("Operation", "Linearize PDF");
    case OperationKind::EditorExport:
        return QCoreApplication::translate("Operation", "Export edited PDF");
    case OperationKind::OrganizePlan:
        return QCoreApplication::translate("Operation", "Export page plan");
    case OperationKind::Annotate:
        return QCoreApplication::translate("Operation", "Add PDF annotations");
    case OperationKind::DocumentTool:
        return QCoreApplication::translate("Operation", "Document processing");
    }
    return QStringLiteral("DocForge");
}

QString operationOutputSuffix(OperationKind kind)
{
    switch (kind) {
    case OperationKind::Merge:
        return QStringLiteral("-merged");
    case OperationKind::Split:
        return QStringLiteral("-part");
    case OperationKind::ExtractPages:
        return QStringLiteral("-extracted");
    case OperationKind::RemovePages:
        return QStringLiteral("-pages-removed");
    case OperationKind::ReorderPages:
        return QStringLiteral("-reordered");
    case OperationKind::RotatePages:
        return QStringLiteral("-rotated");
    case OperationKind::ReversePages:
        return QStringLiteral("-reversed");
    case OperationKind::OddEven:
        return QStringLiteral("-odd");
    case OperationKind::InsertBlank:
        return QStringLiteral("-with-blank");
    case OperationKind::Compress:
        return QStringLiteral("-compressed");
    case OperationKind::PdfToText:
        return QString();
    case OperationKind::PdfToImages:
        return QStringLiteral("-page");
    case OperationKind::ImagesToPdf:
        return QStringLiteral("-images");
    case OperationKind::MetadataEdit:
        return QStringLiteral("-metadata");
    case OperationKind::MetadataStrip:
        return QStringLiteral("-metadata-removed");
    case OperationKind::Repair:
        return QStringLiteral("-repaired");
    case OperationKind::Linearize:
        return QStringLiteral("-linearized");
    case OperationKind::EditorExport:
        return QStringLiteral("-edited");
    case OperationKind::OrganizePlan:
        return QStringLiteral("-organized");
    case OperationKind::Annotate:
        return QStringLiteral("-annotated");
    case OperationKind::DocumentTool:
        return QStringLiteral("-output");
    }
    return QStringLiteral("-output");
}

bool operationRequiresPdf(OperationKind kind)
{
    return kind != OperationKind::ImagesToPdf &&
           kind != OperationKind::DocumentTool;
}

bool operationAcceptsMultipleInputs(OperationKind kind)
{
    return kind == OperationKind::Merge || kind == OperationKind::ImagesToPdf ||
           kind == OperationKind::OrganizePlan ||
           kind == OperationKind::DocumentTool;
}

}  // namespace df
