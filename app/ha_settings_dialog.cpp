// SPDX-License-Identifier: GPL-3.0-or-later
#include "ha_settings_dialog.h"

#include "homeassistant.h"
#include "secret_store.h"

#include <QDialogButtonBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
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

    m_network = new QNetworkAccessManager(this);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    auto *test = buttons->addButton(tr("Test connection"), QDialogButtonBox::ActionRole);
    test->setToolTip(tr("Checks the address, then the token. Nothing is saved."));
    connect(test, &QPushButton::clicked, this, [this] { testConnection(); });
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

// The address is checked first (any HTTP answer counts: the server is there), then the token against
// /api/. The token is what is in the field, or the stored one when the field is empty. Nothing is saved,
// and the token is never shown.
void HaSettingsDialog::testConnection()
{
    QString base = m_url->text().trimmed();
    while (base.endsWith(QLatin1Char('/')))
        base.chop(1);
    const QUrl parsed(base);
    if (!(base.startsWith(QLatin1String("http://")) || base.startsWith(QLatin1String("https://"))) || parsed.host().isEmpty()) {
        showResult(tr("The address must look like https://your-home-assistant:8123"), false);
        return;
    }
    QString token = m_token->text().trimmed();
    if (token.isEmpty())
        token = readHaToken();
    if (token.isEmpty()) {
        showResult(tr("Enter a token first (none is stored)."), false);
        return;
    }
    showResult(tr("Testing the address…"), true);

    QNetworkRequest request(QUrl(base + QStringLiteral("/api/")));
    request.setTransferTimeout(5000);
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, base, token] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool answered = status != 0;
        reply->deleteLater();
        if (!answered) {
            showResult(tr("Cannot reach the address: %1").arg(reply->errorString()), false);
            return;
        }
        testToken(base, token);
    });
}

void HaSettingsDialog::testToken(const QString &base, const QString &token)
{
    QNetworkRequest request(QUrl(base + QStringLiteral("/api/")));
    request.setTransferTimeout(5000);
    request.setRawHeader("Authorization", ("Bearer " + token).toUtf8());
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (status == 200)
            showResult(tr("Connected: the address answers and the token is accepted."), true);
        else if (status == 401)
            showResult(tr("The address answers, but the token was rejected. Create a new token in Home Assistant."), false);
        else
            showResult(tr("Unexpected answer from Home Assistant (HTTP %1).").arg(status), false);
    });
}

void HaSettingsDialog::showResult(const QString &text, bool ok)
{
    m_error->setStyleSheet(ok ? QString() : QStringLiteral("color: #d04040;"));
    m_error->setText(text);
}
