#include "GuiConfigModel.h"
#include "GuiMapWidget.h"
#include "GuiStateMachine.h"
#include "GuiAnchorDialogWidget.h"

#include <QLineEdit>
#include <QPushButton>
#include <QFileDialog>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QHBoxLayout>

GuiConfigStateWidget::GuiConfigStateWidget(
    GuiConfigModel& model,
    QWidget* parent
)
    : QWidget(parent)
    , p_model(&model)
{
    // Create widgets
    m_length = new QLineEdit(this);
    m_width = new QLineEdit(this);

    m_selectImageButton = new QPushButton("Select Map Image", this);
    m_clearButton = new QPushButton("Clear Anchors", this);
    m_runButton = new QPushButton("Run", this);

    m_mapPanel = new GuiMapWidget(this);

    // Initial state
    m_runButton->setEnabled(false);

    // Layout
    auto* layout = new QVBoxLayout(this);

    auto* dimensionsLayout = new QHBoxLayout;
    dimensionsLayout->addWidget(m_length);
    dimensionsLayout->addWidget(m_width);

    auto* buttonsLayout = new QHBoxLayout;
    buttonsLayout->addWidget(m_selectImageButton);
    buttonsLayout->addWidget(m_clearButton);
    buttonsLayout->addWidget(m_runButton);

    layout->addLayout(dimensionsLayout);
    layout->addLayout(buttonsLayout);
    layout->addWidget(m_mapPanel);

    // Connections
    connect(
        m_mapPanel,
        &GuiMapWidget::imageClicked,
        this,
        &GuiConfigStateWidget::onImageClicked
    );

    connect(
        m_selectImageButton,
        &QPushButton::clicked,
        this,
        &GuiConfigStateWidget::selectImage
    );

    connect(
        m_clearButton,
        &QPushButton::clicked,
        this,
        &GuiConfigStateWidget::clearAnchors
    );

    connect(
        m_runButton,
        &QPushButton::clicked,
        this,
        &GuiConfigStateWidget::onRunClicked
    );

    connect(
        m_length,
        &QLineEdit::textChanged,
        this,
        &GuiConfigStateWidget::updateRunButton
    );

    connect(
        m_width,
        &QLineEdit::textChanged,
        this,
        &GuiConfigStateWidget::updateRunButton
    );

    updateRunButton();
}

/* Updates the state of the 'Run' button. */
void GuiConfigStateWidget::updateRunButton() {
    bool validLength = false;
    bool validWidth = false;

    const double length = m_length->text().toDouble(&validLength);
    const double width = m_width->text().toDouble(&validWidth);

    if (validLength)
        p_model->setSpaceLength(length);

    if (validWidth)
        p_model->setSpaceWidth(width);

    m_runButton->setEnabled(p_model->isValid());
}

/* 'Select Map Image' button */
void GuiConfigStateWidget::selectImage() {
    QString path = QFileDialog::getOpenFileName(
        this, "Select Map Image", QString(), "Images (*.png *.jpg *.jpeg *.bmp)");

    if (path.isEmpty())
        return;

    QImage image(path);

    if (image.isNull())
        return;

    p_model->setImagePath(path);
    m_mapPanel->setImage(image);

    p_model->clearAnchors();
    m_mapPanel->clearAnchors();

    updateRunButton();
}

/* Puts a mark in a map */
void GuiConfigStateWidget::onImageClicked(const QPointF& position) {
    m_mapPanel->setAnchorPreview(position);

    GuiAnchorDialogWidget dialog(this);

    if (dialog.exec() != QDialog::Accepted) {
        m_mapPanel->clearAnchorPreview();
        return;
    }

    auto mac = dialog.macAddress();
    // TODO: same as in application session
    auto id = static_cast<AnchorId>(MacHash{}(*mac) & 0xffffff);
    if (!mac || !(p_model->addAnchor(id, position))) {
        m_mapPanel->clearAnchorPreview();
        return;
    }

    m_mapPanel->clearAnchorPreview();
    m_mapPanel->setAnchors(p_model->anchors());

    updateRunButton();
}
/* Clears the map */
void GuiConfigStateWidget::clearAnchors() {
    p_model->clearAnchors();

    m_mapPanel->clearAnchors();

    updateRunButton();
}

/* Changes state to steady if config is finished */
void GuiConfigStateWidget::onRunClicked() {
    if (!p_model->isValid())
        return;

    emit configurationCompleted(p_model->configuration());
}

GuiSteadyStateWidget::GuiSteadyStateWidget(
    const GuiModel& model,
    const GuiConfigModel& cfgModel,
    QWidget* parent
)
    : QWidget(parent)
    , p_model(&model)
    , p_cfgModel(&cfgModel)
{
    m_mapPanel = new GuiMapWidget(this);
    m_textPanel = new QTextBrowser(this);

    auto* layout = new QHBoxLayout(this);

    layout->addWidget(m_mapPanel, 2);
    layout->addWidget(m_textPanel, 1);

    connect(
        m_mapPanel,
        &GuiMapWidget::apClicked,
        this,
        &GuiSteadyStateWidget::onApSelected
    );
}

/* Configures map image and dimensions. */
void GuiSteadyStateWidget::initialize(const GuiConfigModel::Config& config) {
    QImage image(config.imagePath);

    m_mapPanel->setImage(image);

    refresh();
}

/* Refreshes APs and anchors */
void GuiSteadyStateWidget::refresh() {
    m_mapPanel->setAnchors(p_cfgModel->anchors());
    m_mapPanel->setAps(p_model->aps());

    if (m_selectedGuiApId == 0)
        return;

    onApSelected(m_selectedGuiApId);
}

/* GuiAnchor select logic. Displays rogue detection results when clicked. */
void GuiSteadyStateWidget::onApSelected(GuiApID id) {
    m_selectedGuiApId = id;

    const GuiApData* ap = p_model->findAp(id);

    if (ap && ap->status) {
        m_textPanel->setText(
            QString::fromStdString(
                ap->status->estimate.description
            )
        );
    } else {
        m_textPanel->setText("Waiting for analysis results...");
    }
}
