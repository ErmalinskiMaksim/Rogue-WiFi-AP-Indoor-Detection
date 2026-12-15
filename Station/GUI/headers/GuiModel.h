#ifndef GUI_MAP_LOGIC_H
#define GUI_MAP_LOGIC_H

#include "GuiTypes.h"

struct GuiApData {
    GuiAp ap;
    std::optional<GuiApStatus> status;
};

class GuiModel {
public:
    void updatePosition(const GuiApPosition& position);
    void updateStatus(const GuiApStatus& status);

    GuiApList aps() const;

    const GuiApData* findAp(GuiApID id) const;

private:
    std::unordered_map<GuiApID, GuiApData> m_aps;
};

#endif
