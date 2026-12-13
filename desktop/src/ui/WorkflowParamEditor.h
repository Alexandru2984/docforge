#pragma once

#include <QJsonObject>
#include <QWidget>

#include "workflow/Workflow.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLineEdit;
class QSpinBox;

namespace df {

// Compact parameter editor shared by Workflow Studio and batch processing.
// Only parameters of steps that genuinely exist are exposed.
class WorkflowParamEditor : public QWidget
{
    Q_OBJECT

public:
    explicit WorkflowParamEditor(QWidget *parent = nullptr);

    void setStep(const WorkflowStep &step);
    WorkflowStep step() const;
    QJsonObject params() const;

signals:
    void changed();

private:
    void clearForm();
    void buildForm(const WorkflowStep &step);
    void notifyChanged();

    WorkflowStep m_step;
    QFormLayout *m_form{nullptr};
    QLineEdit *m_text{nullptr};
    QLineEdit *m_pages{nullptr};
    QLineEdit *m_languages{nullptr};
    QLineEdit *m_format{nullptr};
    QLineEdit *m_password{nullptr};
    QComboBox *m_mode{nullptr};
    QComboBox *m_preset{nullptr};
    QComboBox *m_profile{nullptr};
    QComboBox *m_tableFormat{nullptr};
    QComboBox *m_position{nullptr};
    QComboBox *m_pageSize{nullptr};
    QComboBox *m_angle{nullptr};
    QSpinBox *m_dpi{nullptr};
    QSpinBox *m_quality{nullptr};
    QSpinBox *m_minRows{nullptr};
    QSpinBox *m_minColumns{nullptr};
    QSpinBox *m_fontSize{nullptr};
    QSpinBox *m_rotation{nullptr};
    QSpinBox *m_start{nullptr};
    QSpinBox *m_margin{nullptr};
    QSpinBox *m_columns{nullptr};
    QSpinBox *m_rows{nullptr};
    QSpinBox *m_marginMm{nullptr};
    QSpinBox *m_gapMm{nullptr};
    QDoubleSpinBox *m_opacity{nullptr};
    QCheckBox *m_deskew{nullptr};
    QCheckBox *m_rotate{nullptr};
    QCheckBox *m_landscape{nullptr};
};

}  // namespace df
