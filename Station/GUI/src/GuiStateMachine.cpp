#include "GuiMapWidget.h"
#include "GuiStateMachine.h"

#include <QLineEdit>
#include <QPushButton>
#include <QFileDialog>
#include <QTextBrowser>

/* Updates the state of the 'Run' button. Unlocking button requires:
 * 1. Space dimensions must be entered
 * 2. Space plan image must be loaded
 * 3. A minimum amount of anchors must be marked in the map
 * */
void ConfigurationStateWidget::updateRunButton() {
    bool validParameters = !m_length->text().isEmpty() && !m_width->text().isEmpty();
    bool validImage = !m_imagePath.isEmpty();
    bool validGuiAnchors = m_anchors.size() == REQUIRED_ANCHORS;

    m_runButton->setEnabled(validParameters && validImage && validGuiAnchors);
}

/* 'Select Map Image' button */
void ConfigurationStateWidget::selectImage() {
    QString path = QFileDialog::getOpenFileName(
        this, "Select Map Image", QString(), "Images (*.png *.jpg *.jpeg *.bmp)");

    if (path.isEmpty())
        return;

    QImage image(path);

    if (image.isNull())
        return;

    m_imagePath = path;
    m_mapPanel->setImage(image);

    m_anchors.clear();
    m_mapPanel->clearAnchors();

    updateRunButton();
}

/* Puts a mark in a map */
void ConfigurationStateWidget::onImageClicked(const QPointF& position) {
    if (m_anchors.size() >= REQUIRED_ANCHORS)
        return;

    m_anchors.push_back({
        .id = 0, // FIXME: must be derived from BSSID
        .position = position
    });

    m_mapPanel->addAnchor(m_anchors.back());

    updateRunButton();
}

/* Clears the map */
void ConfigurationStateWidget::clearAnchors() {
    m_anchors.clear();
    m_mapPanel->clearAnchors();

    updateRunButton();
}

/* Position presenter */
void SteadyStateWidget::onApPositionReceived(const Position& position) {
    m_mapPanel->addAnchor({
        .id = position.id,
        .position = QPointF(position.x, position.y),
    });
}

/* Rogue assessment presenter */
void SteadyStateWidget::onApStatusReceived(const Status& status) {
    m_descriptions[status.id] = status;

    if (status.id == m_selectedGuiAnchorId) {
        m_textPanel->setText(QString::fromStdString(status.text));
    }
}

/* GuiAnchor select logic. Displays rogue detection results when clicked. */
void SteadyStateWidget::onApSelected(GuiAnchorID id) {
    m_selectedGuiAnchorId = id;

    if (auto it = m_descriptions.find(id); it != m_descriptions.end()) {
        m_textPanel->setText(QString::fromStdString(it->second.text));
    }
    else {
        m_textPanel->setText("Waiting for analysis results...");
    }
}
