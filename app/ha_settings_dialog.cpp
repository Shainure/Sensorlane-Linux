// SPDX-License-Identifier: GPL-3.0-or-later
#include "ha_settings_dialog.h"

#include "homeassistant.h"
#include "secret_store.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

HaSettingsDialog::HaSettingsDialog(const std::function<void()> &onSaved, QWidget *parent)
    : QDialog(parent), m_onSaved(onSaved)
{
    setWindowTitle(tr("Home Assistant"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("preferences-system")));
    setAttribute(Qt::WA_DeleteOnClose);

    const HaConfig current = loadHaConfig();
    m_url = new QLineEdit(current.url);
    m_url->setPlaceholderText(QStringLiteral("https://homeassistant.local:8123"));
    m_url->setMinimumWidth(360);

    m_token = new QLineEdit;
    m_token->setEchoMode(QLineEdit::Password);
    m_token->setPlaceholderText(tr("Leave empty to keep the stored token"));

    m_status = new QLabel;
    m_status->setWordWrap(true);
    QString error;
    const bool stored = !readHaToken(&error).isEmpty();
    if (!error.isEmpty())
        m_status->setText(tr("KWallet is not available (%1). A token cannot be saved.").arg(error));
    else
        m_status->setText(stored ? tr("A token is stored in KWallet.") : tr("No token is stored yet."));

    m_error = new QLabel;
    m_error->setWordWrap(true);
    m_error->setStyleSheet(QStringLiteral("color: #d04040;"));

    auto *form = new QFormLayout;
    form->addRow(tr("Address"), m_url);
    form->addRow(tr("Access token"), m_token);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] { save(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_status);
    layout->addWidget(m_error);
    layout->addWidget(buttons);
    m_url->setFocus();
}

void HaSettingsDialog::save()
{
    QString error;
    if (!saveHaConnection(m_url->text(), m_token->text(), &error)) {
        m_error->setText(error);
        return;
    }
    m_token->clear();  // the token does not stay on the screen
    if (m_onSaved)
        m_onSaved();
    accept();
}
