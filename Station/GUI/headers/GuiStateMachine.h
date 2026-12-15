#ifndef GUI_STATE_MACHINE_H
#define GUI_STATE_MACHINE_H

#include "GuiMapWidget.h"
#include "GuiModel.h"
#include "GuiConfigModel.h"

class QTextBrowser;
class QLineEdit;
class QPushButton;

class ConfigurationStateWidget : public QWidget {
    Q_OBJECT

public:
    explicit ConfigurationStateWidget(GuiConfigModel&, QWidget* parent = nullptr);
    virtual ~ConfigurationStateWidget() = default;

signals:
    void configurationCompleted(const GuiConfigModel::Config&);

private slots:
    void selectImage();
    void clearAnchors();
    void onImageClicked(const QPointF&);
    void updateRunButton();
    void onRunClicked();

private:
    QLineEdit* m_length;
    QLineEdit* m_width;

    QPushButton* m_selectImageButton;
    QPushButton* m_clearButton;
    QPushButton* m_runButton;

    GuiMapWidget* m_mapPanel;

    GuiConfigModel* p_model;
};

class SteadyStateWidget : public QWidget {
    Q_OBJECT

public:
    explicit SteadyStateWidget(const GuiModel&, const GuiConfigModel&, QWidget* parent = nullptr);
    virtual ~SteadyStateWidget() = default;

    void initialize(const GuiConfigModel::Config&);
    void refresh();

private slots:
    void onApSelected(GuiApID);

private:
    GuiMapWidget* m_mapPanel;
    QTextBrowser* m_textPanel;
    const GuiModel* p_model;
    const GuiConfigModel* p_cfgModel;

    GuiApID m_selectedGuiApId = 0;
};

#endif
