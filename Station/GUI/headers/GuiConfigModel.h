#ifndef GUI_CONFIG_MODEL_H
#define GUI_CONFIG_MODEL_H

#include "GuiTypes.h"

class GuiConfigModel {
    using AnchorConnectionStates  = 
    std::unordered_map<Mac, AnchorConnectionState, MacHash>;
public:
    struct Config {
        double spaceLength;
        double spaceWidth;
        QString imagePath;
    };

public:
    void setSpaceLength(double length);
    void setSpaceWidth(double width);
    void setImagePath(const QString& path);

    bool addAnchor(const Mac& mac, const QPointF& position);
    void clearAnchors();
    void updateAnchorConnection(const Mac&, AnchorConnectionState);

    bool isValid() const;

    Config configuration() const;
    const GuiAnchorList& anchors() const noexcept;

private:
    double m_spaceLength = 0.0;
    double m_spaceWidth = 0.0;

    QString m_imagePath;
    GuiAnchorList m_anchors;
    AnchorConnectionStates m_connectionStates;

    static constexpr size_t REQUIRED_ANCHORS = 3;
};

#endif
