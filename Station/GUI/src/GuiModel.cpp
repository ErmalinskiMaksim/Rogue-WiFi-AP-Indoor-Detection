#include "GuiModel.h"

void GuiModel::updatePosition(const GuiApPosition& position) {
    auto& data = m_aps[position.id];

    data.ap.id = position.id;
    data.ap.position = QPointF(
        position.estimate.pos.x,
        position.estimate.pos.y
    );
}

void GuiModel::updateStatus(const GuiApStatus& status) {
    auto& data = m_aps[status.id];

    data.ap.id = status.id;
    data.status = status;
}

GuiApList GuiModel::aps() const {
    GuiApList result;
    result.reserve(m_aps.size());

    for (const auto& [id, data] : m_aps)
        result.push_back(data.ap);

    return result;
}

const GuiApData* GuiModel::findAp(GuiApID id) const {
    auto it = m_aps.find(id);

    if (it == m_aps.end())
        return nullptr;

    return &it->second;
}
