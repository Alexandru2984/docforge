#pragma once

#include <QDialog>
#include <QStringList>
#include <QVariantMap>

#include "processing/Operation.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLineEdit;
class QListWidget;
class QSpinBox;
class QTableWidget;

namespace df {

struct ToolRequest
{
    Operation operation;
    QStringList inputs;
    QString outputDir;
    QString baseName;
};

class ToolDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ToolDialog(const QString &title, QWidget *parent = nullptr);

    ToolRequest request() const { return m_request; }

protected:
    void setRequestBase(const QStringList &inputs);
    QWidget *createOutputRow(QFormLayout *form, const QString &label);
    QString outputDirectory() const;
    QString inputBaseName() const;
    bool validateOutputDirectory();
    void accept() override;
    virtual bool validateDialog() { return true; }

    ToolRequest m_request;
    QLineEdit *m_outputDirEdit{nullptr};
    QLineEdit *m_baseNameEdit{nullptr};
};

class FileListWidget : public QWidget
{
    Q_OBJECT

public:
    explicit FileListWidget(QWidget *parent = nullptr);
    void setFilter(const QString &filter);
    void addPaths(const QStringList &paths);
    QStringList paths() const;
    int count() const;

private:
    void addFiles();
    void removeSelected();
    void move(int delta);

    QListWidget *m_list{nullptr};
    QString m_filter;
};

class MergeDialog : public ToolDialog
{
    Q_OBJECT

public:
    explicit MergeDialog(const QStringList &initialInputs, QWidget *parent = nullptr);

protected:
    bool validateDialog() override;

private:
    FileListWidget *m_files{nullptr};
    QLineEdit *m_nameEdit{nullptr};
};

class SplitDialog : public ToolDialog
{
    Q_OBJECT

public:
    explicit SplitDialog(const QString &input, int pageCount,
                         QWidget *parent = nullptr);

protected:
    bool validateDialog() override;

private:
    void updateMode();

    QComboBox *m_mode{nullptr};
    QSpinBox *m_chunkSize{nullptr};
    QTableWidget *m_ranges{nullptr};
    QString m_input;
    int m_pageCount{0};
};

class PagesDialog : public ToolDialog
{
    Q_OBJECT

public:
    explicit PagesDialog(OperationKind kind, const QString &input, int pageCount,
                         QWidget *parent = nullptr);

protected:
    bool validateDialog() override;

private:
    OperationKind m_kind;
    QLineEdit *m_pages{nullptr};
    QString m_input;
    int m_pageCount{0};
};

class ReorderDialog : public ToolDialog
{
    Q_OBJECT

public:
    explicit ReorderDialog(const QString &input, int pageCount,
                           QWidget *parent = nullptr);

protected:
    bool validateDialog() override;

private:
    QLineEdit *m_order{nullptr};
    QString m_input;
    int m_pageCount{0};
};

class RotateDialog : public ToolDialog
{
    Q_OBJECT

public:
    explicit RotateDialog(const QString &input, int pageCount,
                          QWidget *parent = nullptr);

protected:
    bool validateDialog() override;

private:
    QComboBox *m_angle{nullptr};
    QLineEdit *m_pages{nullptr};
    QString m_input;
    int m_pageCount{0};
};

class BlankDialog : public ToolDialog
{
    Q_OBJECT

public:
    explicit BlankDialog(const QString &input, int pageCount,
                         QWidget *parent = nullptr);

protected:
    bool validateDialog() override;

private:
    void updateSizeMode();

    QSpinBox *m_afterPage{nullptr};
    QSpinBox *m_count{nullptr};
    QComboBox *m_sizeMode{nullptr};
    QDoubleSpinBox *m_widthMm{nullptr};
    QDoubleSpinBox *m_heightMm{nullptr};
    QString m_input;
};

class CompressDialog : public ToolDialog
{
    Q_OBJECT

public:
    explicit CompressDialog(const QString &input, QWidget *parent = nullptr);

protected:
    bool validateDialog() override;

private:
    void updatePreset();

    QComboBox *m_preset{nullptr};
    QSpinBox *m_dpi{nullptr};
    QSpinBox *m_quality{nullptr};
    QString m_input;
};

class RenderImagesDialog : public ToolDialog
{
    Q_OBJECT

public:
    explicit RenderImagesDialog(const QString &input, int pageCount,
                                QWidget *parent = nullptr);

protected:
    bool validateDialog() override;

private:
    QLineEdit *m_pages{nullptr};
    QSpinBox *m_dpi{nullptr};
    QComboBox *m_format{nullptr};
    QString m_input;
    int m_pageCount{0};
};

class ImagesToPdfDialog : public ToolDialog
{
    Q_OBJECT

public:
    explicit ImagesToPdfDialog(const QStringList &initialInputs,
                               QWidget *parent = nullptr);

protected:
    bool validateDialog() override;

private:
    FileListWidget *m_files{nullptr};
    QComboBox *m_pageSize{nullptr};
    QSpinBox *m_margin{nullptr};
    QLineEdit *m_nameEdit{nullptr};
};

class MetadataDialog : public ToolDialog
{
    Q_OBJECT

public:
    MetadataDialog(const QString &input, const QVariantMap &values,
                   QWidget *parent = nullptr);

protected:
    bool validateDialog() override;

private:
    void updateEnabled();

    QCheckBox *m_removeAll{nullptr};
    QLineEdit *m_title{nullptr};
    QLineEdit *m_author{nullptr};
    QLineEdit *m_subject{nullptr};
    QLineEdit *m_keywords{nullptr};
    QLineEdit *m_creator{nullptr};
    QLineEdit *m_producer{nullptr};
    QString m_input;
};

class SimpleOperationDialog : public ToolDialog
{
    Q_OBJECT

public:
    explicit SimpleOperationDialog(OperationKind kind, const QString &input,
                                   QWidget *parent = nullptr);

protected:
    bool validateDialog() override { return validateOutputDirectory(); }
};

}  // namespace df
