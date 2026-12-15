#ifndef GUI_MAP_WIDGET_H
#define GUI_MAP_WIDGET_H

#include "GuiTypes.h"

#include <QWidget>
#include <QApplication>
#include <QImage>
#include <QString>

class GuiMapWidget : public QWidget {
    Q_OBJECT
public:
    explicit GuiMapWidget(QWidget* parent = nullptr);
    virtual ~GuiMapWidget() = default;

    void setImage(const QImage& image);
    void clearAnchors();

    void addAnchor(const GuiAnchor& anchor);
    void setAnchors(const GuiAnchorList& anchor);

    void addAp(const GuiAp& ap);
    void setAps(const GuiApList& anchor);

    void setAnchorPreview(const QPointF& position);
    void clearAnchorPreview();

signals:
    void imageClicked(const QPointF& imagePosition);
    void apClicked(GuiApID id);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    QPointF widgetToImage(const QPointF& point) const;
    QRectF imageDisplayRect() const;

    void drawAnchors(QPainter& painter);
    void drawAps(QPainter& painter);
    void drawAnchorPreview(QPainter& painter);

    QColor anchorColor(const GuiAnchor& anchor) const;

private:
    QImage m_image;
    GuiAnchorList m_anchors;
    GuiApList m_aps;
    std::optional<QPointF> m_anchorPreview;
};

#endif
