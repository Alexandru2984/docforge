#pragma once

#include <QDialog>
#include <QJsonObject>
#include <QSet>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTabWidget;
class QWidget;

namespace df {

class JobManager;

class DocumentToolsDialog : public QDialog
{
    Q_OBJECT

public:
    DocumentToolsDialog(JobManager *jobs, const QString &currentSource,
                        const QString &defaultOutputDir, int pageCount = 0,
                        QWidget *parent = nullptr);

    int tabCount() const;
    // Exposed so acceptance tests can exercise real job publication without
    // driving native file dialogs. Normal use goes through the tab actions.
    quint64 submitOperation(const QString &title, const QString &helper,
                            const QStringList &helperArguments,
                            const QJsonObject &plan, const QStringList &inputs,
                            const QString &outputName, const QString &outputDir,
                            const QString &validationPassword = {});

signals:
    void openOutputRequested(const QString &path);
    void outputsReady(const QStringList &paths);

private:
    void buildUi();
    QWidget *buildOcrTab();
    QWidget *buildConvertTab();
    QWidget *buildTablesTab();
    QWidget *buildCompareTab();
    QWidget *buildRedactTab();
    QWidget *buildUtilitiesTab();
    QString chooseFile(const QString &title, const QString &suffix,
                       const QString &filter);
    QString chooseDirectory(const QString &title);
    QString suggestedName(const QString &suffix) const;
    void setStatus(const QString &text);

    JobManager *m_jobs{nullptr};
    QString m_source;
    QString m_outputDir;
    int m_pageCount{0};
    QLabel *m_status{nullptr};
    QTabWidget *m_tabs{nullptr};
    QSet<quint64> m_pending;

    QCheckBox *m_ocrEnglish{nullptr};
    QCheckBox *m_ocrRomanian{nullptr};
    QLineEdit *m_ocrExtraLanguages{nullptr};
    QComboBox *m_ocrMode{nullptr};
    QCheckBox *m_ocrDeskew{nullptr};
    QCheckBox *m_ocrRotate{nullptr};
    QCheckBox *m_ocrSidecar{nullptr};
    QLabel *m_officePath{nullptr};
    QComboBox *m_docxMode{nullptr};
    QLineEdit *m_docxPages{nullptr};
    QComboBox *m_pdfaProfile{nullptr};
    QSpinBox *m_tableMinRows{nullptr};
    QComboBox *m_tableFormat{nullptr};
    QLineEdit *m_tablePages{nullptr};
    QLineEdit *m_compareRight{nullptr};
    QComboBox *m_compareMode{nullptr};
    QLineEdit *m_redactTerms{nullptr};
    QLineEdit *m_redactPages{nullptr};
    QSpinBox *m_redactX{nullptr};
    QSpinBox *m_redactY{nullptr};
    QSpinBox *m_redactWidth{nullptr};
    QSpinBox *m_redactHeight{nullptr};
    QComboBox *m_imposeMode{nullptr};
    QSpinBox *m_imposeColumns{nullptr};
    QSpinBox *m_imposeRows{nullptr};
    QComboBox *m_secureMode{nullptr};
    QLineEdit *m_secureUserPassword{nullptr};
    QLineEdit *m_secureOwnerPassword{nullptr};
};

}  // namespace df
