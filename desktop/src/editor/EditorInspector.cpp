#include "editor/EditorInspector.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#include "app/Icons.h"
#include "app/Theme.h"
#include "editor/EditorDocument.h"
#include "editor/EditorText.h"

namespace df {
namespace {

QLabel *sectionLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setProperty("role", "section");
    return label;
}

QFrame *separator(QWidget *parent)
{
    auto *line = new QFrame(parent);
    line->setFrameShape(QFrame::HLine);
    line->setProperty("role", "separator");
    return line;
}

void setButtonIcon(QToolButton *button, const QString &name)
{
    button->setIcon(themeIcon(name));
    button->setIconSize(QSize(16, 16));
    button->setAutoRaise(true);
    button->setCheckable(true);
}

QString swatchStyle(const QColor &color)
{
    return QStringLiteral("QPushButton { background: %1; border: 1px solid %2;"
                          " border-radius: 4px; min-height: 18px; }")
        .arg(color.name(QColor::HexArgb), tokens().borderStrong.name());
}

}  // namespace

EditorInspector::EditorInspector(QWidget *parent) : QWidget(parent)
{
    buildUi();
    updateEnabled();
}

void EditorInspector::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *header = new QWidget(this);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(10, 8, 8, 6);
    m_summary = new QLabel(tr("No selection"), header);
    m_summary->setObjectName(QStringLiteral("InspectorSummary"));
    QFont summaryFont = m_summary->font();
    summaryFont.setBold(true);
    m_summary->setFont(summaryFont);
    headerLayout->addWidget(m_summary);
    headerLayout->addStretch();
    m_visible = new QToolButton(header);
    m_visible->setObjectName(QStringLiteral("InspectorVisible"));
    setButtonIcon(m_visible, QStringLiteral("eye"));
    m_visible->setToolTip(tr("Show object"));
    m_lock = new QToolButton(header);
    m_lock->setObjectName(QStringLiteral("InspectorLock"));
    setButtonIcon(m_lock, QStringLiteral("lock"));
    m_lock->setToolTip(tr("Lock object"));
    headerLayout->addWidget(m_visible);
    headerLayout->addWidget(m_lock);
    root->addWidget(header);
    root->addWidget(separator(this));

    setMinimumWidth(330);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_content = new QWidget(scroll);
    auto *content = new QVBoxLayout(m_content);
    content->setContentsMargins(10, 8, 10, 12);
    content->setSpacing(8);

    m_hint = new QLabel(
        tr("Select an object on the page to edit its properties."), m_content);
    m_hint->setWordWrap(true);
    m_hint->setProperty("role", "muted");
    content->addWidget(m_hint);

    content->addWidget(sectionLabel(tr("Text"), m_content));
    m_text = new QPlainTextEdit(m_content);
    m_text->setObjectName(QStringLiteral("InspectorText"));
    m_text->setPlaceholderText(tr("Object text"));
    m_text->setMinimumHeight(70);
    m_text->setMaximumHeight(120);
    content->addWidget(m_text);

    auto *textRow = new QHBoxLayout;
    textRow->setSpacing(3);
    m_bold = new QToolButton(m_content);
    m_bold->setObjectName(QStringLiteral("InspectorBold"));
    setButtonIcon(m_bold, QStringLiteral("text-add"));
    m_bold->setText(tr("B"));
    m_bold->setToolTip(tr("Bold"));
    m_italic = new QToolButton(m_content);
    m_italic->setObjectName(QStringLiteral("InspectorItalic"));
    setButtonIcon(m_italic, QStringLiteral("edit-text"));
    m_italic->setToolTip(tr("Italic"));
    m_underline = new QToolButton(m_content);
    m_underline->setObjectName(QStringLiteral("InspectorUnderline"));
    setButtonIcon(m_underline, QStringLiteral("align-left"));
    m_underline->setToolTip(tr("Underline"));
    m_strikeout = new QToolButton(m_content);
    m_strikeout->setObjectName(QStringLiteral("InspectorStrikeout"));
    setButtonIcon(m_strikeout, QStringLiteral("align-right"));
    m_strikeout->setToolTip(tr("Strikeout"));
    textRow->addWidget(m_bold);
    textRow->addWidget(m_italic);
    textRow->addWidget(m_underline);
    textRow->addWidget(m_strikeout);
    textRow->addSpacing(8);
    m_alignLeft = new QToolButton(m_content);
    setButtonIcon(m_alignLeft, QStringLiteral("align-left"));
    m_alignLeft->setToolTip(tr("Align left"));
    m_alignCenter = new QToolButton(m_content);
    setButtonIcon(m_alignCenter, QStringLiteral("align-center"));
    m_alignCenter->setToolTip(tr("Align center"));
    m_alignRight = new QToolButton(m_content);
    setButtonIcon(m_alignRight, QStringLiteral("align-right"));
    m_alignRight->setToolTip(tr("Align right"));
    m_alignJustify = new QToolButton(m_content);
    setButtonIcon(m_alignJustify, QStringLiteral("outline"));
    m_alignJustify->setToolTip(tr("Justify"));
    textRow->addWidget(m_alignLeft);
    textRow->addWidget(m_alignCenter);
    textRow->addWidget(m_alignRight);
    textRow->addWidget(m_alignJustify);
    textRow->addStretch();
    content->addLayout(textRow);

    auto *fontRow = new QHBoxLayout;
    m_font = new QFontComboBox(m_content);
    m_font->setObjectName(QStringLiteral("InspectorFont"));
    m_font->setMinimumWidth(120);
    m_size = new QDoubleSpinBox(m_content);
    m_size->setObjectName(QStringLiteral("InspectorSize"));
    m_size->setRange(4, 300);
    m_size->setDecimals(1);
    m_size->setSuffix(tr(" pt"));
    m_size->setFixedWidth(78);
    fontRow->addWidget(m_font, 1);
    fontRow->addWidget(m_size);
    content->addLayout(fontRow);

    auto *textColorRow = new QFormLayout;
    textColorRow->setContentsMargins(0, 0, 0, 0);
    textColorRow->setHorizontalSpacing(8);
    m_textColor = new QPushButton(m_content);
    m_textColor->setObjectName(QStringLiteral("InspectorTextColor"));
    m_textColor->setFixedSize(34, 20);
    m_textColor->setToolTip(tr("Text color"));
    textColorRow->addRow(tr("Text color"), m_textColor);
    m_lineSpacing = new QDoubleSpinBox(m_content);
    m_lineSpacing->setObjectName(QStringLiteral("InspectorLineSpacing"));
    m_lineSpacing->setRange(0.8, 4.0);
    m_lineSpacing->setSingleStep(0.1);
    m_lineSpacing->setFixedWidth(78);
    textColorRow->addRow(tr("Line spacing"), m_lineSpacing);
    m_paragraphSpacing = new QDoubleSpinBox(m_content);
    m_paragraphSpacing->setObjectName(QStringLiteral("InspectorParagraphSpacing"));
    m_paragraphSpacing->setRange(0, 200);
    m_paragraphSpacing->setSingleStep(1);
    m_paragraphSpacing->setSuffix(tr(" pt"));
    m_paragraphSpacing->setFixedWidth(84);
    textColorRow->addRow(tr("Paragraph spacing"), m_paragraphSpacing);
    m_indent = new QDoubleSpinBox(m_content);
    m_indent->setObjectName(QStringLiteral("InspectorIndent"));
    m_indent->setRange(0, 500);
    m_indent->setSingleStep(1);
    m_indent->setSuffix(tr(" pt"));
    m_indent->setFixedWidth(84);
    textColorRow->addRow(tr("First-line indent"), m_indent);
    content->addLayout(textColorRow);

    m_wrap = new QCheckBox(tr("Wrap text inside the object"), m_content);
    m_wrap->setObjectName(QStringLiteral("InspectorWrap"));
    content->addWidget(m_wrap);
    auto *heightRow = new QHBoxLayout;
    m_autoHeight = new QCheckBox(tr("Grow height with the text"), m_content);
    m_autoHeight->setObjectName(QStringLiteral("InspectorAutoHeight"));
    m_fitText = new QPushButton(tr("Fit text"), m_content);
    m_fitText->setObjectName(QStringLiteral("InspectorFitText"));
    m_fitText->setFlat(true);
    m_fitText->setToolTip(tr("Shrink the font until the text fits the box"));
    heightRow->addWidget(m_autoHeight, 1);
    heightRow->addWidget(m_fitText);
    content->addLayout(heightRow);
    m_overflow = new QLabel(m_content);
    m_overflow->setObjectName(QStringLiteral("InspectorOverflow"));
    m_overflow->setWordWrap(true);
    m_overflow->setStyleSheet(QStringLiteral("color: #c06a00;"));
    m_overflow->hide();
    content->addWidget(m_overflow);
    m_collision = new QLabel(m_content);
    m_collision->setObjectName(QStringLiteral("InspectorCollision"));
    m_collision->setWordWrap(true);
    m_collision->setStyleSheet(QStringLiteral("color: #c06a00;"));
    m_collision->hide();
    content->addWidget(m_collision);
    content->addWidget(separator(m_content));

    content->addWidget(sectionLabel(tr("Geometry"), m_content));
    auto *geometry = new QGridLayout;
    geometry->setHorizontalSpacing(6);
    geometry->setVerticalSpacing(4);
    const auto makeSpin = [this](int minimum, int maximum) {
        auto *spin = new QSpinBox(m_content);
        spin->setRange(minimum, maximum);
        spin->setFixedWidth(82);
        return spin;
    };
    m_x = makeSpin(-100000, 100000);
    m_y = makeSpin(-100000, 100000);
    m_width = makeSpin(1, 100000);
    m_height = makeSpin(1, 100000);
    m_x->setObjectName(QStringLiteral("InspectorX"));
    m_y->setObjectName(QStringLiteral("InspectorY"));
    m_width->setObjectName(QStringLiteral("InspectorWidth"));
    m_height->setObjectName(QStringLiteral("InspectorHeight"));
    geometry->addWidget(new QLabel(tr("X"), m_content), 0, 0);
    geometry->addWidget(m_x, 0, 1);
    geometry->addWidget(new QLabel(tr("Y"), m_content), 0, 2);
    geometry->addWidget(m_y, 0, 3);
    geometry->addWidget(new QLabel(tr("Width"), m_content), 1, 0);
    geometry->addWidget(m_width, 1, 1);
    geometry->addWidget(new QLabel(tr("Height"), m_content), 1, 2);
    geometry->addWidget(m_height, 1, 3);
    content->addLayout(geometry);
    auto *rotationRow = new QHBoxLayout;
    m_rotation = new QDoubleSpinBox(m_content);
    m_rotation->setObjectName(QStringLiteral("InspectorRotation"));
    m_rotation->setRange(-360, 360);
    m_rotation->setDecimals(1);
    m_rotation->setSuffix(tr("°"));
    m_rotation->setFixedWidth(84);
    m_aspect = new QCheckBox(tr("Lock aspect ratio"), m_content);
    m_aspect->setObjectName(QStringLiteral("InspectorAspect"));
    rotationRow->addWidget(new QLabel(tr("Rotation"), m_content));
    rotationRow->addWidget(m_rotation);
    rotationRow->addSpacing(10);
    rotationRow->addWidget(m_aspect);
    rotationRow->addStretch();
    content->addLayout(rotationRow);
    content->addWidget(separator(m_content));

    content->addWidget(sectionLabel(tr("Appearance"), m_content));
    auto *appearance = new QGridLayout;
    appearance->setHorizontalSpacing(6);
    appearance->setVerticalSpacing(5);
    m_fillColor = new QPushButton(m_content);
    m_fillColor->setObjectName(QStringLiteral("InspectorFillColor"));
    m_fillColor->setFixedSize(34, 20);
    m_fillColor->setToolTip(tr("Fill color"));
    m_borderColor = new QPushButton(m_content);
    m_borderColor->setObjectName(QStringLiteral("InspectorBorderColor"));
    m_borderColor->setFixedSize(34, 20);
    m_borderColor->setToolTip(tr("Border color"));
    m_borderWidth = new QDoubleSpinBox(m_content);
    m_borderWidth->setObjectName(QStringLiteral("InspectorBorderWidth"));
    m_borderWidth->setRange(0, 50);
    m_borderWidth->setSingleStep(0.5);
    m_borderWidth->setDecimals(1);
    m_borderWidth->setSuffix(tr(" pt"));
    m_borderWidth->setFixedWidth(78);
    appearance->addWidget(new QLabel(tr("Fill"), m_content), 0, 0);
    appearance->addWidget(m_fillColor, 0, 1);
    appearance->addWidget(new QLabel(tr("Border"), m_content), 0, 2);
    appearance->addWidget(m_borderColor, 0, 3);
    appearance->addWidget(new QLabel(tr("Width"), m_content), 1, 0);
    appearance->addWidget(m_borderWidth, 1, 1);
    content->addLayout(appearance);

    auto *opacityRow = new QHBoxLayout;
    m_opacity = new QSlider(Qt::Horizontal, m_content);
    m_opacity->setObjectName(QStringLiteral("InspectorOpacity"));
    m_opacity->setRange(0, 100);
    m_opacityValue = new QLabel(QStringLiteral("100%"), m_content);
    m_opacityValue->setFixedWidth(42);
    opacityRow->addWidget(new QLabel(tr("Opacity"), m_content));
    opacityRow->addWidget(m_opacity, 1);
    opacityRow->addWidget(m_opacityValue);
    content->addLayout(opacityRow);

    content->addStretch();
    scroll->setWidget(m_content);
    root->addWidget(scroll, 1);

    m_textTimer = new QTimer(this);
    m_textTimer->setSingleShot(true);
    m_textTimer->setInterval(400);
    connect(m_textTimer, &QTimer::timeout, this, [this] {
        if (m_updating || !m_document)
            return;
        const QString text = m_text->toPlainText();
        mutate([text](EditorObject &object) {
            object.text = text;
            if (object.autoHeight) {
                const QList<EditorTextLine> lines = layoutEditorText(object);
                const qreal needed = editorTextHeight(lines, object) + 4.0;
                if (needed > object.rect.height())
                    object.rect.setHeight(needed);
            }
        });
    });

    connect(m_text, &QPlainTextEdit::textChanged, this,
            [this] { scheduleTextCommit(); });
    connect(m_font, &QFontComboBox::currentFontChanged, this,
            [this](const QFont &font) {
                if (m_updating || !m_document)
                    return;
                mutate([font](EditorObject &object) {
                    object.fontFamily = font.family();
                });
            });
    connect(m_size, &QDoubleSpinBox::editingFinished, this, [this] {
        if (m_updating || !m_document)
            return;
        const qreal size = m_size->value();
        mutate([size](EditorObject &object) { object.pointSize = size; });
    });
    connect(m_lineSpacing, &QDoubleSpinBox::editingFinished, this, [this] {
        if (m_updating || !m_document)
            return;
        const qreal spacing = m_lineSpacing->value();
        mutate([spacing](EditorObject &object) { object.lineSpacing = spacing; });
    });
    connect(m_paragraphSpacing, &QDoubleSpinBox::editingFinished, this, [this] {
        if (m_updating || !m_document)
            return;
        const qreal spacing = m_paragraphSpacing->value();
        mutate([spacing](EditorObject &object) {
            object.paragraphSpacing = spacing;
        });
    });
    connect(m_indent, &QDoubleSpinBox::editingFinished, this, [this] {
        if (m_updating || !m_document)
            return;
        const qreal indent = m_indent->value();
        mutate([indent](EditorObject &object) { object.indent = indent; });
    });
    connect(m_bold, &QToolButton::toggled, this, [this](bool checked) {
        if (!m_updating && m_document)
            mutate([checked](EditorObject &object) { object.bold = checked; });
    });
    connect(m_italic, &QToolButton::toggled, this, [this](bool checked) {
        if (!m_updating && m_document)
            mutate([checked](EditorObject &object) { object.italic = checked; });
    });
    connect(m_underline, &QToolButton::toggled, this, [this](bool checked) {
        if (!m_updating && m_document)
            mutate([checked](EditorObject &object) { object.underline = checked; });
    });
    connect(m_strikeout, &QToolButton::toggled, this, [this](bool checked) {
        if (!m_updating && m_document)
            mutate([checked](EditorObject &object) { object.strikeout = checked; });
    });
    const auto alignButton = [this](QToolButton *button, EditorTextAlign align) {
        connect(button, &QToolButton::clicked, this, [this, align] {
            if (m_updating || !m_document)
                return;
            mutate([align](EditorObject &object) { object.align = align; });
            updateFromSelection();
        });
    };
    alignButton(m_alignLeft, EditorTextAlign::Left);
    alignButton(m_alignCenter, EditorTextAlign::Center);
    alignButton(m_alignRight, EditorTextAlign::Right);
    alignButton(m_alignJustify, EditorTextAlign::Justify);
    connect(m_wrap, &QCheckBox::toggled, this, [this](bool checked) {
        if (!m_updating && m_document)
            mutate([checked](EditorObject &object) { object.wrap = checked; });
    });
    connect(m_fitText, &QPushButton::clicked, this, [this] {
        if (m_updating || !m_document)
            return;
        mutate([](EditorObject &object) {
            if (!object.isTextual())
                return;
            qreal size = object.pointSize;
            while (size > 4.0) {
                const QList<EditorTextLine> lines = layoutEditorText(object);
                if (editorTextHeight(lines, object) <= object.rect.height())
                    break;
                size -= 0.5;
                object.pointSize = size;
            }
        });
        updateFromSelection();
    });
    connect(m_autoHeight, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_updating || !m_document)
            return;
        mutate([checked](EditorObject &object) {
            object.autoHeight = checked;
            if (checked && object.isTextual()) {
                const QList<EditorTextLine> lines = layoutEditorText(object);
                const qreal needed = editorTextHeight(lines, object) + 4.0;
                if (needed > object.rect.height())
                    object.rect.setHeight(needed);
            }
        });
        updateFromSelection();
    });
    connect(m_aspect, &QCheckBox::toggled, this, [this](bool checked) {
        if (!m_updating && m_document)
            mutate([checked](EditorObject &object) { object.aspectLocked = checked; });
    });
    const auto geometryCommit = [this] {
        if (m_updating || !m_document)
            return;
        const QRectF rect(m_x->value(), m_y->value(), m_width->value(),
                          m_height->value());
        mutate([rect](EditorObject &object) {
            const QRectF old = object.rect;
            object.rect = rect;
            if (object.isPath() && old.width() > 0 && old.height() > 0) {
                const qreal sx = rect.width() / old.width();
                const qreal sy = rect.height() / old.height();
                for (QPointF &point : object.points) {
                    point = QPointF(rect.left() + (point.x() - old.left()) * sx,
                                    rect.top() + (point.y() - old.top()) * sy);
                }
            }
        });
    };
    for (QSpinBox *spin : {m_x, m_y, m_width, m_height})
        connect(spin, &QSpinBox::editingFinished, this, geometryCommit);
    connect(m_rotation, &QDoubleSpinBox::editingFinished, this, [this] {
        if (m_updating || !m_document)
            return;
        const qreal rotation = m_rotation->value();
        mutate([rotation](EditorObject &object) { object.rotation = rotation; });
    });
    connect(m_textColor, &QPushButton::clicked, this,
            [this] { chooseColor(m_textColor); });
    connect(m_fillColor, &QPushButton::clicked, this,
            [this] { chooseColor(m_fillColor); });
    connect(m_borderColor, &QPushButton::clicked, this,
            [this] { chooseColor(m_borderColor); });
    connect(m_borderWidth, &QDoubleSpinBox::editingFinished, this, [this] {
        if (m_updating || !m_document)
            return;
        const qreal width = m_borderWidth->value();
        mutate([width](EditorObject &object) { object.borderWidth = width; });
    });
    connect(m_opacity, &QSlider::valueChanged, this, [this](int value) {
        m_opacityValue->setText(QStringLiteral("%1%").arg(value));
        if (m_updating || !m_document)
            return;
        const qreal opacity = value / 100.0;
        mutate([opacity](EditorObject &object) { object.opacity = opacity; });
    });
    connect(m_lock, &QToolButton::clicked, this, [this] {
        if (!m_document)
            return;
        const bool locked = m_lock->isChecked();
        m_document->setLocked(locked);
        updateFromSelection();
    });
    connect(m_visible, &QToolButton::clicked, this, [this] {
        if (!m_document)
            return;
        m_document->setVisible(m_visible->isChecked());
        updateFromSelection();
    });
}

void EditorInspector::setDocument(EditorDocument *document)
{
    if (m_document)
        disconnect(m_document, nullptr, this, nullptr);
    m_document = document;
    if (m_document) {
        connect(m_document, &EditorDocument::selectionChanged, this,
                &EditorInspector::updateFromSelection);
        connect(m_document, &EditorDocument::changed, this,
                &EditorInspector::updateFromSelection);
    }
    updateFromSelection();
}

void EditorInspector::refresh()
{
    updateFromSelection();
}

void EditorInspector::updateEnabled()
{
    const bool hasSelection = m_document && m_document->hasSelection();
    m_content->setEnabled(hasSelection);
    m_lock->setEnabled(hasSelection);
    m_visible->setEnabled(hasSelection);
    m_hint->setVisible(!hasSelection);
}

void EditorInspector::updateFromSelection()
{
    if (!m_document)
        return;
    const bool hasSelection = m_document->hasSelection();
    updateEnabled();
    if (!hasSelection) {
        m_summary->setText(tr("No selection"));
        return;
    }
    const int count = m_document->selection().size();
    m_summary->setText(count == 1 ? tr("Object properties")
                                  : tr("%1 objects selected").arg(count));
    if (count != 1)
        return;
    const EditorObject *object =
        m_document->object(*m_document->selection().constBegin());
    if (!object)
        return;

    m_updating = true;
    const QSignalBlocker textBlocker(m_text);
    const QSignalBlocker fontBlocker(m_font);
    const QSignalBlocker sizeBlocker(m_size);
    const QSignalBlocker spacingBlocker(m_lineSpacing);
    const QSignalBlocker xBlocker(m_x);
    const QSignalBlocker yBlocker(m_y);
    const QSignalBlocker widthBlocker(m_width);
    const QSignalBlocker heightBlocker(m_height);
    const QSignalBlocker rotationBlocker(m_rotation);
    const QSignalBlocker borderBlocker(m_borderWidth);
    const QSignalBlocker opacityBlocker(m_opacity);

    m_text->setPlainText(object->text);
    m_text->setEnabled(object->isTextual());
    m_font->setCurrentFont(QFont(object->fontFamily));
    m_font->setEnabled(object->isTextual());
    m_size->setValue(object->pointSize);
    m_size->setEnabled(object->isTextual());
    m_lineSpacing->setValue(object->lineSpacing);
    m_lineSpacing->setEnabled(object->isTextual());
    m_paragraphSpacing->setValue(object->paragraphSpacing);
    m_paragraphSpacing->setEnabled(object->isTextual());
    m_indent->setValue(object->indent);
    m_indent->setEnabled(object->isTextual());
    m_bold->setChecked(object->bold);
    m_italic->setChecked(object->italic);
    m_underline->setChecked(object->underline);
    m_strikeout->setChecked(object->strikeout);
    for (QToolButton *button : {m_bold, m_italic, m_underline, m_strikeout})
        button->setEnabled(object->isTextual());
    m_alignLeft->setChecked(object->align == EditorTextAlign::Left);
    m_alignCenter->setChecked(object->align == EditorTextAlign::Center);
    m_alignRight->setChecked(object->align == EditorTextAlign::Right);
    m_alignJustify->setChecked(object->align == EditorTextAlign::Justify);
    m_wrap->setChecked(object->wrap);
    m_wrap->setEnabled(object->isTextual());
    m_autoHeight->setChecked(object->autoHeight);
    m_autoHeight->setEnabled(object->isTextual());
    m_fitText->setEnabled(object->isTextual());
    if (object->isTextual()) {
        const QList<EditorTextLine> lines = layoutEditorText(*object);
        const qreal needed = editorTextHeight(lines, *object);
        if (!object->autoHeight && needed > object->rect.height() + 1.0) {
            m_overflow->setText(
                tr("The text overflows the fixed box height (%1 pt needed).")
                    .arg(qRound(needed + 4)));
            m_overflow->show();
        } else {
            m_overflow->hide();
        }
    } else {
        m_overflow->hide();
    }
    const EditorCollisions collisions = m_document->collisionsFor(*object);
    if (collisions.any()) {
        QStringList parts;
        if (collisions.pageBounds)
            parts.append(tr("extends beyond the page edge"));
        if (collisions.overlayObjects > 0)
            parts.append(tr("overlaps %1 overlay object(s)")
                             .arg(collisions.overlayObjects));
        if (collisions.existingTextRegions > 0)
            parts.append(tr("overlaps %1 existing text region(s)")
                             .arg(collisions.existingTextRegions));
        m_collision->setText(tr("Possible collision: %1.").arg(parts.join(
            QStringLiteral(", "))));
        m_collision->show();
    } else {
        m_collision->hide();
    }
    m_x->setValue(qRound(object->rect.x()));
    m_y->setValue(qRound(object->rect.y()));
    m_width->setValue(qRound(object->rect.width()));
    m_height->setValue(qRound(object->rect.height()));
    m_rotation->setValue(object->rotation);
    m_aspect->setChecked(object->aspectLocked);
    m_textColor->setStyleSheet(swatchStyle(object->color));
    m_fillColor->setStyleSheet(swatchStyle(object->fill));
    m_borderColor->setStyleSheet(swatchStyle(object->border));
    m_borderWidth->setValue(object->borderWidth);
    m_opacity->setValue(qRound(object->opacity * 100));
    m_opacityValue->setText(
        QStringLiteral("%1%").arg(qRound(object->opacity * 100)));
    m_lock->setChecked(object->locked);
    m_visible->setChecked(object->visible);
    m_updating = false;
}

void EditorInspector::mutate(
    const std::function<void(EditorObject &)> &mutator)
{
    if (!m_document)
        return;
    m_document->mutateSelected(mutator);
}

void EditorInspector::chooseColor(QPushButton *button)
{
    if (!m_document || !m_document->hasSelection())
        return;
    const EditorObject *object =
        m_document->object(*m_document->selection().constBegin());
    if (!object)
        return;
    QColor initial = object->color;
    if (button == m_fillColor)
        initial = object->fill;
    else if (button == m_borderColor)
        initial = object->border;
    const QColor color =
        QColorDialog::getColor(initial, this, tr("Choose color"),
                               QColorDialog::ShowAlphaChannel);
    if (!color.isValid())
        return;
    if (button == m_borderColor) {
        mutate([color](EditorObject &object) {
            object.border = color;
            if (object.borderWidth <= 0)
                object.borderWidth = 1;
        });
    } else if (button == m_fillColor) {
        mutate([color](EditorObject &object) { object.fill = color; });
    } else {
        mutate([color](EditorObject &object) { object.color = color; });
    }
    updateFromSelection();
}

void EditorInspector::scheduleTextCommit()
{
    if (m_updating || !m_document)
        return;
    m_textTimer->start();
}

}  // namespace df
