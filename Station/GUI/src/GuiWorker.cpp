#include "GuiWorker.h"

GuiWorker::GuiWorker(AnchorConnectionQueue& cq, ApPositionQueue& pq, ApStatusQueue& sq 
        , int argc, char** argv)
    : m_worker(argc, argv)
    , m_gui(pq, sq, cq)
{
    m_gui.setWindowTitle("Station - GUI Test");
    m_gui.resize(1200, 800);
    m_gui.show();
}

int GuiWorker::run() {
    return m_worker.exec();
}
