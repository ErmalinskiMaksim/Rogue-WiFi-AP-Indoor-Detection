#include "GuiWorker.h"

GuiWorker::GuiWorker(ApPositionQueue& pq, ApStatusQueue& sq, AnchorConnectionQueue& cq
        , int argc, char** argv)
    : m_workingThread(argc, argv)
    , m_gui(pq, sq, cq)
{
    m_gui.setWindowTitle("Station - GUI Test");
    m_gui.resize(1200, 800);
    m_gui.show();
}

int GuiWorker::run() {
    return m_workingThread.exec();
}
