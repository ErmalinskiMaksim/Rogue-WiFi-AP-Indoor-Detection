#include "GuiMapWidget.h"
#include <QPen>
#include <QPainter>
#include <QMouseEvent>

GuiMapWidget::GuiMapWidget(QWidget* parent)
    : QWidget(parent)
{
    setMinimumSize(300, 200);
}

void GuiMapWidget::setImage(const QImage& image) {
    m_image = image;
    m_anchorPreview.reset(); // untypical
    update();
}

/* Image boundary */
QRectF GuiMapWidget::imageDisplayRect() const {
    if (m_image.isNull())
        return {};

    QSizeF scaledSize = m_image.size();
    scaledSize.scale(size(), Qt::KeepAspectRatio);

    const QPointF topLeft(
        (width() - scaledSize.width()) / 2.0,
        (height() - scaledSize.height()) / 2.0
    );

    return QRectF(topLeft, scaledSize);
}

/* Coordinate conversion */
QPointF GuiMapWidget::widgetToImage(const QPointF& point) const {
    const QRectF displayRect = imageDisplayRect();

    if (displayRect.isEmpty())
        return {};

    const QPointF relative = point - displayRect.topLeft();

    return QPointF(
        relative.x() * m_image.width() / displayRect.width(),
        relative.y() * m_image.height() / displayRect.height()
    );
}

/* Remove all placed anchors */
void GuiMapWidget::clearAnchors() {
    m_anchors.clear();
    m_anchorPreview.reset();
    update();
}

/* Place an anchor */
void GuiMapWidget::addAnchor(const GuiAnchor& anchor) {
    m_anchors.push_back(anchor);
    update();
}

/* Place a list of anchors */
void GuiMapWidget::setAnchors(const GuiAnchorList& anchors) {
    m_anchors = anchors;
    update();
}

/* Place an AP */
void GuiMapWidget::addAp(const GuiAp& ap) {
    m_aps.push_back(ap);
    update();
}

/* Place a list of APs */
void GuiMapWidget::setAps(const GuiApList& aps) {
    m_aps = aps;
    update();
}

/* Place an anchor preview */
void GuiMapWidget::setAnchorPreview(const QPointF& position) {
    m_anchorPreview = position;
    update();
}

/* Remove an anchor preview */
void GuiMapWidget::clearAnchorPreview() {
    m_anchorPreview.reset();
    update();
}

/* Select anchor color depending on connection state */
QColor GuiMapWidget::anchorColor(const GuiAnchor& anchor) const {
    switch (anchor.state) {
    case AnchorConnectionState::Connected:
        return QColor(40, 120, 255);

    case AnchorConnectionState::Disconnected:
        return QColor(255, 150, 30);

    default:
        return QColor(130, 130, 130);
    }
}

/* Draw anchors */
void GuiMapWidget::drawAnchors(QPainter& painter) {
    const QRectF imageRect = imageDisplayRect();

    if (imageRect.isEmpty())
        return;

    const double scaleX = imageRect.width() / m_image.width();
    const double scaleY = imageRect.height() / m_image.height();

    for (const auto& anchor : m_anchors) {
        const QPointF center(
            imageRect.left() + anchor.position.x() * scaleX,
            imageRect.top() + anchor.position.y() * scaleY
        );

        const QColor color = anchorColor(anchor);

        painter.setPen(QPen(Qt::black, 1.5));
        painter.setBrush(color);

        constexpr double radius = 7.0;
        painter.drawEllipse(center, radius, radius);

        if (anchor.selected) {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(Qt::white, 2.0));
            painter.drawEllipse(center, radius + 3, radius + 3);
        }
    }
}

/* Draw APs */
// TODO: make a template 
void GuiMapWidget::drawAps(QPainter& painter) {
    const QRectF imageRect = imageDisplayRect();

    if (imageRect.isEmpty())
        return;

    const double scaleX = imageRect.width() / m_image.width();
    const double scaleY = imageRect.height() / m_image.height();

    for (const auto& ap : m_aps) {
        const QPointF center(
            imageRect.left() + ap.position.x() * scaleX,
            imageRect.top() + ap.position.y() * scaleY
        );

        constexpr double radius = 6.0;

        QPolygonF diamond {
            center + QPointF(0, -radius),
            center + QPointF(radius, 0),
            center + QPointF(0, radius),
            center + QPointF(-radius, 0)
        };

        painter.setPen(QPen(Qt::black, 1.0));
        painter.setBrush(QColor(180, 70, 220));
        painter.drawPolygon(diamond);

        if (ap.selected) {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(Qt::white, 2.0));
            painter.drawEllipse(center, radius + 4, radius + 4);
        }
    }
}

/* Draw anchor preview */
void GuiMapWidget::drawAnchorPreview(QPainter& painter) {
    if (!m_anchorPreview)
        return;

    const QRectF imageRect = imageDisplayRect();

    if (imageRect.isEmpty())
        return;

    const QPointF center(
        imageRect.left()
            + m_anchorPreview->x() * imageRect.width() / m_image.width(),

        imageRect.top()
            + m_anchorPreview->y() * imageRect.height() / m_image.height()
    );

    painter.setPen(QPen(QColor(255, 255, 255, 180), 2));
    painter.setBrush(QColor(255, 255, 255, 80));

    painter.drawEllipse(center, 9, 9);
}

/* Draw all */
void GuiMapWidget::paintEvent(QPaintEvent*) {
    QPainter painter(this);

    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), palette().window());

    if (m_image.isNull())
        return;

    const QRectF displayRect = imageDisplayRect();

    painter.drawImage(displayRect, m_image);

    drawAnchors(painter);
    drawAps(painter);
    drawAnchorPreview(painter);
}

/* Process mouse press: if clicked on AP emit a signal */
void GuiMapWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || m_image.isNull())
        return;

    const QPointF position = event->pos();
    const QRectF imageRect = imageDisplayRect();

    if (!imageRect.contains(position))
        return;

    // Check whether an AP was clicked.
    constexpr double hitRadius = 10.0;
    constexpr double hitRadiusSquared = hitRadius * hitRadius;

    const GuiAp* closestAp = nullptr;
    double closestDistance = hitRadiusSquared;

    const double scaleX = imageRect.width() / m_image.width();
    const double scaleY = imageRect.height() / m_image.height();

    for (const auto& ap : m_aps) {
        const QPointF apPosition(
            imageRect.left() + ap.position.x() * scaleX,
            imageRect.top() + ap.position.y() * scaleY
        );

        const QPointF delta = position - apPosition;
        const double distance =
            delta.x() * delta.x() + delta.y() * delta.y();

        if (distance <= closestDistance) {
            closestDistance = distance;
            closestAp = &ap;
        }
    }

    if (closestAp) {
        emit apClicked(closestAp->id);
        return;
    }

    emit imageClicked(widgetToImage(position));
}
