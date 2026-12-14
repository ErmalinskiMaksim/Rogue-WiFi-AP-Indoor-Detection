#ifndef GUI_STATE_MACHINE_H
#define GUI_STATE_MACHINE_H

#include <unordered_map>

#include "GuiMapWidget.h"
#include "GuiInputDispatcher.h"


struct Configuration {
    double spaceLength;
    double spaceWidth;
    QString imagePath;
};

class QTextBrowser;
class QLineEdit;
class QPushButton;

class ConfigurationStateWidget : public QWidget {
    Q_OBJECT

public:
    explicit ConfigurationStateWidget(QWidget* parent = nullptr);

    Configuration configuration() const;

signals:
    void configurationCompleted(const Configuration& config);

private slots:
    void selectImage();
    void clearAnchors();
    void onImageClicked(const QPointF&);
    void updateRunButton();

private:
    QLineEdit* m_length;
    QLineEdit* m_width;

    QPushButton* m_selectImageButton;
    QPushButton* m_clearButton;
    QPushButton* m_runButton;

    MapPanel* m_mapPanel;

    QString m_imagePath;
    GuiAnchorList m_anchors;

    static constexpr size_t REQUIRED_ANCHORS = 3;
};

class SteadyStateWidget : public QWidget {
    Q_OBJECT

public:
    explicit SteadyStateWidget(QWidget* parent = nullptr);

    void initialize(const Configuration& config, const GuiAnchorList& initialAnchors);

public slots:
    void onApPositionReceived(const Position&);
    void onApStatusReceived(const Status&);

private slots:
    void onApSelected(GuiApID);

private:
    using GuiApDescriptionDict = std::unordered_map<GuiApID, Description>;

    MapPanel* m_mapPanel;
    QTextBrowser* m_textPanel;

    GuiApDescriptionDict m_descriptions;
    GuiAnchorID m_selectedGuiAnchorId = 0;
};

#endif
