#pragma once

#include <QWidget>

#include <functional>

#include "editor/EditorObject.h"

class QCheckBox;
class QColor;
class QComboBox;
class QDoubleSpinBox;
class QFontComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QSpinBox;
class QTimer;
class QToolButton;

namespace df {

class EditorDocument;

class EditorInspector : public QWidget
{
    Q_OBJECT

public:
    explicit EditorInspector(QWidget *parent = nullptr);

    void setDocument(EditorDocument *document);
    void refresh();

private:
    void buildUi();
    void updateEnabled();
    void updateFromSelection();
    void mutate(const std::function<void(EditorObject &)> &mutator);
    void chooseColor(QPushButton *button);
    void scheduleTextCommit();

    EditorDocument *m_document{nullptr};
    bool m_updating{false};
    QLabel *m_summary{nullptr};
    QLabel *m_hint{nullptr};
    QWidget *m_content{nullptr};
    QPlainTextEdit *m_text{nullptr};
    QFontComboBox *m_font{nullptr};
    QDoubleSpinBox *m_size{nullptr};
    QDoubleSpinBox *m_lineSpacing{nullptr};
    QDoubleSpinBox *m_paragraphSpacing{nullptr};
    QDoubleSpinBox *m_indent{nullptr};
    QToolButton *m_bold{nullptr};
    QToolButton *m_italic{nullptr};
    QToolButton *m_underline{nullptr};
    QToolButton *m_strikeout{nullptr};
    QToolButton *m_alignLeft{nullptr};
    QToolButton *m_alignCenter{nullptr};
    QToolButton *m_alignRight{nullptr};
    QToolButton *m_alignJustify{nullptr};
    QCheckBox *m_wrap{nullptr};
    QCheckBox *m_autoHeight{nullptr};
    QLabel *m_overflow{nullptr};
    QLabel *m_collision{nullptr};
    QPushButton *m_fitText{nullptr};
    QSpinBox *m_x{nullptr};
    QSpinBox *m_y{nullptr};
    QSpinBox *m_width{nullptr};
    QSpinBox *m_height{nullptr};
    QCheckBox *m_aspect{nullptr};
    QDoubleSpinBox *m_rotation{nullptr};
    QPushButton *m_textColor{nullptr};
    QPushButton *m_fillColor{nullptr};
    QPushButton *m_borderColor{nullptr};
    QDoubleSpinBox *m_borderWidth{nullptr};
    QSlider *m_opacity{nullptr};
    QLabel *m_opacityValue{nullptr};
    QToolButton *m_lock{nullptr};
    QToolButton *m_visible{nullptr};
    QTimer *m_textTimer{nullptr};
};

}  // namespace df
