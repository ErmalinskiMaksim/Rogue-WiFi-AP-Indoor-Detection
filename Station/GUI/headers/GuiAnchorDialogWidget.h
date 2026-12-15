#ifndef GUI_ANCHOR_DIALOG_H
#define GUI_ANCHOR_DIALOG_H

#include "Common.h"

#include <QDialog>

class QLineEdit;

class GuiAnchorDialogWidget : public QDialog {
    Q_OBJECT

public:
    explicit GuiAnchorDialogWidget(QWidget* parent = nullptr);
    virtual ~GuiAnchorDialogWidget() = default;

    std::optional<Mac> macAddress() const;

private slots:
    void validateInput();

private:

    static std::optional<Mac> parseMac(const QString& mac) {
        const QStringList parts = mac.split(':');

        if (parts.size() != 6)
            return std::nullopt;

        Mac result{};

        for (unsigned i = 0; i < 6; ++i) {
            bool ok = false;
            const uint value = parts[i].toUInt(&ok, 16);

            if (!ok || value > 0xFF || parts[i].size() != 2)
                return std::nullopt;

            result[i] = static_cast<uint8_t>(value);
        }

        return result;
    }

private:
    QLineEdit* m_macEdit;
    QPushButton* m_okButton;
};

#endif
