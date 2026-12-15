#ifndef GUI_WORKER_H
#define GUI_WORKER_H

#include "GuiEngine.h"
#include <QApplication>

class GuiWorker {
public:
    explicit GuiWorker(ApPositionQueue&, ApStatusQueue&, AnchorConnectionQueue&
            , int, char**);

    int run();

private:
    QApplication m_workingThread;
    GuiEngine m_gui;
};

#endif // !GUI_WORKER_H
