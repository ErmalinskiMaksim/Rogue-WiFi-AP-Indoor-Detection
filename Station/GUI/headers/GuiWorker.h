#ifndef GUI_WORKER_H
#define GUI_WORKER_H

#include "GuiEngine.h"
#include <QApplication>

class GuiWorker {
public:
    explicit GuiWorker(AnchorConnectionQueue&, ApPositionQueue&, ApStatusQueue&
            , int, char**);

    int run();

private:
    QApplication m_worker;
    GuiEngine m_gui;
};

#endif // !GUI_WORKER_H
