// SPDX-License-Identifier: GPL-3.0-or-later
// The Home Assistant connection: the address, and the access token (kept in KWallet). Opened from the
// tray and the panel menus. The token field is never filled in: an empty token keeps the stored one.
#pragma once

#include <QDialog>
#include <functional>

class QLabel;
class QLineEdit;
class QNetworkAccessManager;

class HaSettingsDialog : public QDialog
{
public:
    // onSaved runs after the address and token are stored (the app reconnects then).
    HaSettingsDialog(const std::function<void()> &onSaved, QWidget *parent = nullptr);

private:
    void save();
    void testConnection();
    void testToken(const QString &base, const QString &token);
    void showResult(const QString &text, bool ok);

    QNetworkAccessManager *m_network = nullptr;

    std::function<void()> m_onSaved;
    QLineEdit *m_url = nullptr;
    QLineEdit *m_token = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_error = nullptr;
};
