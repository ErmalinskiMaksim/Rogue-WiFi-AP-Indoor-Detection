#include "GuiEngine.h"

#include <QStackedWidget>
#include <QVBoxLayout>
#include <QTimer>

GuiEngine::GuiEngine(
        ApPositionQueue& positionQueue
        , ApStatusQueue& statusQueue
        , AnchorConnectionQueue& connQueue
        , QWidget* parent
    )
    : QWidget(parent)
    , m_consumer(positionQueue, statusQueue, connQueue, m_model, m_configModel)
{
    // timer
    m_timer = new QTimer(this);

    connect(
        m_timer,
        &QTimer::timeout,
        this,
        &GuiEngine::processIncomingMessages
    );

    // states
    m_configWidget = new ConfigurationStateWidget(m_configModel, this);
    m_steadyWidget = new SteadyStateWidget(m_model, m_configModel, this);

    // widget
    m_stack = new QStackedWidget(this);
    m_stack->addWidget(m_configWidget);
    m_stack->addWidget(m_steadyWidget);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(m_stack);

    connect(
        m_configWidget,
        &ConfigurationStateWidget::configurationCompleted,
        this,
        &GuiEngine::enterSteadyState
    );

    m_stack->setCurrentWidget(m_configWidget);

    m_timer->start(20); // mili
}

void GuiEngine::enterSteadyState(const GuiConfigModel::Config& config) {
    if (m_state == State::Steady)
        return;

    m_steadyWidget->initialize(config);

    m_state = State::Steady;

    m_stack->setCurrentWidget(m_steadyWidget);
}

void GuiEngine::processIncomingMessages() {
    if (!m_consumer.processMessages())
        return;

    if (m_state == State::Steady)
        m_steadyWidget->refresh();
}
