#ifndef GUI_MAP_WIDGET_H
#define GUI_MAP_WIDGET_H

#include <QWidget>
#include <QApplication>
#include <QImage>
#include <QPointF>
#include <QString>

#include <vector>
#include <cstdint>

//////////////////////////////////////////////
/// GUI ANCHOR
//////////////////////////////////////////////

using GuiAnchorID = uint32_t;

struct GuiAnchor {
    GuiAnchorID id;
    QPointF position;
    bool selected = false;
};

using GuiAnchorList = std::vector<GuiAnchor>;

//////////////////////////////////////////////
/// GUI AP
//////////////////////////////////////////////

using GuiApID = uint32_t;
struct GuiAp {
    GuiApID id;
    QPointF position;
    bool selected = false;
};

using GuiApList = std::vector<GuiAp>;

//////////////////////////////////////////////
/// MAP
//////////////////////////////////////////////

class MapPanel : public QWidget {
    Q_OBJECT
public:
    explicit MapPanel(QWidget* parent = nullptr);

    void setImage(const QImage& image);
    void clearAnchors();

    void addAnchor(const GuiAnchor& anchor);
    void setAnchors(const GuiAnchorList& anchor);

    void addAp(const GuiAp& ap);

signals:
    void imageClicked(const QPointF& imagePosition);
    void apClicked(GuiApID id);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    QPointF widgetToImage(const QPointF& point) const;
    QRectF imageDisplayRect() const;

    QImage m_image;
    GuiAnchorList m_marks;
};

#endif
