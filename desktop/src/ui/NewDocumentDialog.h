#pragma once

#include <QDialog>
#include <QJsonObject>
#include <QPageSize>
#include "flow/FlowDocument.h"
#include <QSizeF>

class QComboBox;
class QDoubleSpinBox;
class QTextEdit;
class QLineEdit;
class QSpinBox;
class QCheckBox;

namespace df {

class Database;

// A small flowing-document editor powered by QTextDocument. It is an explicit
// document creation path, not an automatic conversion of opened PDF files.
class NewDocumentDialog : public QDialog
{
    Q_OBJECT

public:
    explicit NewDocumentDialog(QWidget *parent = nullptr,
                               Database *database = nullptr);

    bool exportToPdf(const QString &path, QString *error = nullptr);
    QString html() const;
    void setHtml(const QString &html);
    bool insertImageFile(const QString &path, QString *error = nullptr);
    void insertTableRows(int rows, int columns);
    void insertPageBreak();
    FlowSettings flowSettings() const;
    QJsonObject flowState() const;
    bool restoreFlowState(const QJsonObject &state, QString *error = nullptr);
    bool saveDraftToFile(const QString &name, const QString &path,
                         QString *error = nullptr);
    bool loadDraftFromFile(const QString &path, QString *error = nullptr);

signals:
    void documentExported(const QString &path);

private:
    void buildUi();
    void insertImage();
    void insertTable();
    QSizeF pageSizePoints() const;
    bool portrait() const;

    Database *m_database{nullptr};
    QTextEdit *m_editor{nullptr};
    QComboBox *m_pageSize{nullptr};
    QComboBox *m_orientation{nullptr};
    QDoubleSpinBox *m_margin{nullptr};
    QLineEdit *m_headerLeft{nullptr};
    QLineEdit *m_headerCenter{nullptr};
    QLineEdit *m_headerRight{nullptr};
    QLineEdit *m_footerLeft{nullptr};
    QLineEdit *m_footerCenter{nullptr};
    QLineEdit *m_footerRight{nullptr};
    QSpinBox *m_startPage{nullptr};
    QCheckBox *m_skipFirstHeader{nullptr};
    QDoubleSpinBox *m_headerSpacing{nullptr};
    QDoubleSpinBox *m_footerSpacing{nullptr};
};

}  // namespace df
