#pragma once

#include <QList>
#include <QString>

#include <variant>

namespace df {

enum class OperationKind {
    Merge,
    Split,
    ExtractPages,
    RemovePages,
    ReorderPages,
    RotatePages,
    ReversePages,
    OddEven,
    InsertBlank,
    Compress,
    PdfToText,
    PdfToImages,
    ImagesToPdf,
    MetadataEdit,
    MetadataStrip,
    Repair,
    Linearize,
    EditorExport,
    OrganizePlan,
    Annotate,
    DocumentTool,
};

enum class SplitMode {
    EachPage,
    Chunks,
    Ranges,
};

enum class CompressionPreset {
    Lossless,
    Balanced,
    High,
};

enum class RasterFormat {
    Png,
    Jpeg,
};

struct SplitRange
{
    QString name;
    QString pages;
};

struct MergeOptions
{
    QString outputName;
};

struct SplitOptions
{
    SplitMode mode{SplitMode::EachPage};
    int chunkSize{10};
    QList<SplitRange> ranges;
};

struct PagesOptions
{
    QString pages{QStringLiteral("1-z")};
};

struct ReorderOptions
{
    QList<int> order;
};

struct RotationSpec
{
    int angle{90};
    QString pages{QStringLiteral("1-z")};
};

struct RotateOptions
{
    QList<RotationSpec> rotations;
};

struct BlankOptions
{
    int afterPage{0};  // 0 inserts at the beginning
    int count{1};
    bool useFirstPageSize{true};
    double widthPt{595};
    double heightPt{842};
};

struct CompressOptions
{
    CompressionPreset preset{CompressionPreset::Balanced};
    int dpi{150};
    int quality{80};
};

struct RenderImagesOptions
{
    QString pages{QStringLiteral("1-z")};
    int dpi{150};
    RasterFormat format{RasterFormat::Png};
};

struct ImagesToPdfOptions
{
    QString pageSize{QStringLiteral("auto")};  // auto, a4, a3, letter, legal
    int marginMm{0};
    QString outputName;
};

struct MetadataOptions
{
    QString title;
    QString author;
    QString subject;
    QString keywords;
    QString creator;
    QString producer;
};

// The plan is a JSON document produced by the editor or page organizer. It is
// executed by the project-scoped Python helper runtime and published through
// the same staging and validation path as the native operations.
struct HelperPlanOptions
{
    QString planJson;
    QString outputName;
    QString helper;  // editor_export.py or organizer.py
};

struct DocumentToolOptions
{
    QString helper;
    QStringList helperArguments;
    QString planJson;
    QString outputName;  // primary staged file name; helpers may emit more
    QString validationPassword;  // for intentionally encrypted PDF outputs
};

using OperationOptions =
    std::variant<std::monostate, MergeOptions, SplitOptions, PagesOptions,
                 ReorderOptions, RotateOptions, BlankOptions, CompressOptions,
                 RenderImagesOptions, ImagesToPdfOptions, MetadataOptions,
                 HelperPlanOptions, DocumentToolOptions>;

struct Operation
{
    OperationKind kind{OperationKind::Merge};
    OperationOptions options;
    QString title;  // optional user-facing title for generic tools
};

QString operationKindId(OperationKind kind);
QString operationTitle(OperationKind kind);
QString operationOutputSuffix(OperationKind kind);
bool operationRequiresPdf(OperationKind kind);
bool operationAcceptsMultipleInputs(OperationKind kind);

}  // namespace df
