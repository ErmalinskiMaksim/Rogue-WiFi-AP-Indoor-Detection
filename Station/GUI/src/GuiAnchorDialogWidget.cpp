#include "GuiAnchorDialogWidget.h"

#include <QVBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

GuiAnchorDialogWidget::GuiAnchorDialogWidget(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle("Add Anchor");
    setModal(true);

    auto* layout = new QVBoxLayout(this);

    auto* label = new QLabel("Enter anchor MAC address:", this);

    m_macEdit = new QLineEdit(this);
    m_macEdit->setPlaceholderText("AA:BB:CC:DD:EE:FF");

    m_okButton = new QPushButton("OK", this);
    m_okButton->setEnabled(false);

    auto* cancelButton = new QPushButton("Cancel", this);

    auto* buttons = new QHBoxLayout;
    buttons->addWidget(m_okButton);
    buttons->addWidget(cancelButton);

    layout->addWidget(label);
    layout->addWidget(m_macEdit);
    layout->addLayout(buttons);

    connect(
        m_macEdit,
        &QLineEdit::textChanged,
        this,
        &GuiAnchorDialogWidget::validateInput
    );

    connect(
        m_okButton,
        &QPushButton::clicked,
        this,
        &QDialog::accept
    );

    connect(
        cancelButton,
        &QPushButton::clicked,
        this,
        &QDialog::reject
    );

    m_macEdit->setFocus();
}

void GuiAnchorDialogWidget::validateInput() {
    m_okButton->setEnabled(
        parseMac(m_macEdit->text()).has_value()
    );
}

std::optional<Mac> GuiAnchorDialogWidget::macAddress() const {
    if (result() != QDialog::Accepted)
        return std::nullopt;

    return parseMac(m_macEdit->text());
}
