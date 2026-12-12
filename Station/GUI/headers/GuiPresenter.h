#include <QWidget>
#include <QApplication>
#include <QImage>
#include <QPointF>
#include <vector>
#include <cstdint>

#include <QString>

struct Configuration
{
    double parameter1;
    double parameter2;
    QString imagePath;
};

struct Circle
{
    std::uint64_t id;
    QPointF position;
    bool selected = false;
};

class ImagePanel : public QWidget
{
    Q_OBJECT

public:
    explicit ImagePanel(QWidget* parent = nullptr);

    void setImage(const QImage& image);
    void clearCircles();

    void addCircle(const Circle& circle);
    void setCircles(const std::vector<Circle>& circles);

signals:
    void imageClicked(const QPointF& imagePosition);
    void circleClicked(std::uint64_t id);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    QPointF widgetToImage(const QPointF& point) const;
    QRectF imageDisplayRect() const;

    QImage m_image;
    std::vector<Circle> m_circles;
};


class QLineEdit;
class QPushButton;

class ConfigurationWidget : public QWidget
{
    Q_OBJECT

public:
    explicit ConfigurationWidget(QWidget* parent = nullptr);

    Configuration configuration() const;

signals:
    void configurationCompleted(
        const Configuration& config);

private slots:
    void selectImage();
    void clearCircles();
    void onImageClicked(const QPointF& position);
    void updateRunButton();

private:
    QLineEdit* m_parameter1;
    QLineEdit* m_parameter2;

    QPushButton* m_selectImageButton;
    QPushButton* m_clearButton;
    QPushButton* m_runButton;

    ImagePanel* m_imagePanel;

    QString m_imagePath;
    std::vector<Circle> m_circles;

    static constexpr std::size_t REQUIRED_CIRCLES = 3;
};
