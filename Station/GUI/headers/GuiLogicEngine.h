#include <QWidget>
#include <unordered_map>

#include "GuiPresenter.h"

struct Position {};
struct Description{};

class QTextBrowser;

class SteadyStateWidget : public QWidget
{
    Q_OBJECT

public:
    explicit SteadyStateWidget(QWidget* parent = nullptr);

    void initialize(
        const Configuration& config,
        const std::vector<Circle>& initialCircles);

public slots:
    void onPositionReceived(const Position& position);
    void onDescriptionReceived(const Description& description);

private slots:
    void onCircleSelected(std::uint64_t id);

private:
    ImagePanel* m_imagePanel;
    QTextBrowser* m_textPanel;

    std::unordered_map<std::uint64_t, Description>
        m_descriptions;

    std::uint64_t m_selectedCircleId = 0;
};
