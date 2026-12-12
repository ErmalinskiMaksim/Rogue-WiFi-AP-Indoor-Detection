#include "GuiPresenter.h"
#include <QLineEdit>
#include <QPushButton>
#include <QFileDialog>

void ConfigurationWidget::updateRunButton()
{
    bool validParameters =
        !m_parameter1->text().isEmpty() &&
        !m_parameter2->text().isEmpty();

    bool validImage = !m_imagePath.isEmpty();

    bool validCircles =
        m_circles.size() == REQUIRED_CIRCLES;

    m_runButton->setEnabled(
        validParameters &&
        validImage &&
        validCircles
    );
}

void ConfigurationWidget::selectImage()
{
    QString path = QFileDialog::getOpenFileName(
        this,
        "Select image",
        QString(),
        "Images (*.png *.jpg *.jpeg *.bmp)"
    );

    if (path.isEmpty())
        return;

    QImage image(path);

    if (image.isNull())
        return;

    m_imagePath = path;
    m_imagePanel->setImage(image);

    m_circles.clear();
    m_imagePanel->clearCircles();

    updateRunButton();
}

void ConfigurationWidget::onImageClicked(
    const QPointF& position)
{
    if (m_circles.size() >= REQUIRED_CIRCLES)
        return;

    Circle circle;
    circle.id = m_circles.size();
    circle.position = position;

    m_circles.push_back(circle);

    m_imagePanel->addCircle(circle);

    updateRunButton();
}

void ConfigurationWidget::clearCircles()
{
    m_circles.clear();
    m_imagePanel->clearCircles();

    updateRunButton();
}
