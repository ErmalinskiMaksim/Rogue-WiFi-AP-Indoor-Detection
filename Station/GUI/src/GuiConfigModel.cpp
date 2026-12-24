#include "GuiConfigModel.h"

void GuiConfigModel::setSpaceLength(double length) {
    m_spaceLength = length;
}

void GuiConfigModel::setSpaceWidth(double width) {
    m_spaceWidth = width;
}

void GuiConfigModel::setImagePath(const QString& path) {
    m_imagePath = path;
}

bool GuiConfigModel::addAnchor(AnchorId id, const QPointF& position) {
    if (m_anchors.size() >= REQUIRED_ANCHORS)
        return false;

    // TODO: it's horrible, do something about it? Add a set?
    const auto duplicate = std::find_if(
        m_anchors.begin(),
        m_anchors.end(),
        [&id](const GuiAnchor& anchor) {
            return anchor.id == id;
        }
    );

    if (duplicate != m_anchors.end())
        return false;

    auto conn = m_connectionStates.find(id);
    auto state = conn != m_connectionStates.end()
        ? conn->second
        : AnchorConnectionState::Disconnected;

    m_anchors.push_back({
        .id = id,
        .position = position,
        .state = state
    });

    return true;
}

void GuiConfigModel::clearAnchors() {
    m_anchors.clear();
}

void GuiConfigModel::updateAnchorConnection(AnchorId id, AnchorConnectionState state) {
    m_connectionStates.insert_or_assign(id, state);

    auto it = std::find_if(
        m_anchors.begin(),
        m_anchors.end(),
        [&id](const GuiAnchor& anchor) {
            return anchor.id == id;
        }
    );

    if (it != m_anchors.end())
        it->state = state;
}

bool GuiConfigModel::isValid() const {
    return m_spaceLength > 0.0
        && m_spaceWidth > 0.0
        && !m_imagePath.isEmpty()
        && m_anchors.size() >= REQUIRED_ANCHORS;
}

GuiConfigModel::Config GuiConfigModel::configuration() const {
    return {
        .spaceLength = m_spaceLength,
        .spaceWidth = m_spaceWidth,
        .imagePath = m_imagePath
    };
}

const GuiAnchorList& GuiConfigModel::anchors() const noexcept {
    return m_anchors;
}

