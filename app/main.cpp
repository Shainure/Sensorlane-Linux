// SPDX-License-Identifier: GPL-3.0-or-later
// Sensorlane. Modes:
//
//   sensorlane [profile.json]                 preview window, redrawn every second
//   sensorlane --desktop [profile.json]       borderless window, drag it anywhere
//       [--click-through]                     (clickThrough is saved)
//   sensorlane --editor [profile.json]        the profile editor (new profile if none)
//   sensorlane --list-screens                 the screens and their geometry
//   sensorlane --list-sensors                 the sensor catalogue with current values
//   sensorlane --render-once out.png [p]      one frame to a PNG, then exit
#include "app_controller.h"
#include "profile.h"
#include "renderer.h"
#include "sensorhub.h"
#include "secret_store.h"
#include "settings.h"

#include <termios.h>
#include <unistd.h>

#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QScreen>
#include <QStandardPaths>
#include <QTextStream>
#include <QThread>
#include <QTimer>

#include <cstdio>

namespace {

int listScreens()
{
    QTextStream out(stdout);
    const QScreen *primary = QGuiApplication::primaryScreen();
    out << "name\tgeometry\tscale\tprimary\n";
    for (const QScreen *screen : QGuiApplication::screens()) {
        const QRect g = screen->geometry();
        out << screen->name() << '\t' << g.width() << 'x' << g.height() << '+' << g.x() << '+' << g.y()
            << '\t' << screen->devicePixelRatio() << '\t' << (screen == primary ? "yes" : "no") << '\n';
    }
    return 0;
}

int listSensors()
{
    SensorHub hub;
    // Home Assistant's states arrive over the WebSocket: give them a moment, then list.
    QEventLoop settle;
    QTimer::singleShot(2000, &settle, &QEventLoop::quit);
    settle.exec();
    hub.discover();
    QTextStream out(stdout);
    out << "key\tgroup\tname\tunit\tnow\n";
    QSet<QString> all;
    for (const SensorInfo &s : hub.catalogue())
        all.insert(s.key);
    hub.setWanted(all);
    QElapsedTimer clock;
    clock.start();
    hub.poll(0);
    QThread::msleep(1000);
    hub.poll(clock.elapsed() / 1000.0);
    for (const SensorInfo &info : hub.catalogue()) {
        const Reading r = hub.reading(info.key);
        QString value = QStringLiteral("unavailable");
        if (r.ok())
            value = info.isText ? r.text : QString::number(r.number, 'f', 2);
        else if (r.status == ReadStatus::Denied)
            value = QStringLiteral("denied");
        out << info.key << '\t' << info.group << '\t' << info.name << '\t' << info.unit << '\t' << value << '\n';
    }
    return 0;
}

int renderOnce(const QString &output, const QString &profilePath)
{
    Profile profile;
    QStringList errors;
    if (!loadProfile(profilePath, profile, errors)) {
        for (const QString &e : std::as_const(errors))
            fprintf(stderr, "%s\n", qPrintable(e));
        return 1;
    }
    SensorHub hub;
    hub.discover();
    hub.setWanted(profile.keys());
    QElapsedTimer clock;
    clock.start();
    // Rates need two reads, and the history needs a few samples: poll three times, a second apart.
    for (int i = 0; i < 3; ++i) {
        hub.poll(clock.elapsed() / 1000.0);
        if (i < 2)
            QThread::msleep(1000);
    }
    const QImage image = renderProfile(profile, hub);
    if (!image.save(output)) {
        fprintf(stderr, "cannot write %s\n", qPrintable(output));
        return 1;
    }
    printf("%s\n", qPrintable(output));
    return 0;
}

// The bundled demo, found from the current folder or from the build layout (build/bin/sensorlane).
QString defaultProfilePath()
{
    const QStringList candidates = {
        QStringLiteral("examples/demo.json"),
        QStringLiteral("../examples/demo.json"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../../examples/demo.json"),
        // An installed copy (install.sh): the starter profile in the data folder.
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/sensorlane/starter.json"),
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c))
            return c;
    }
    return candidates.at(0);  // not found: loadProfile reports the path
}

}  // namespace

// Reads the token from the terminal, without echo, and stores it in KWallet. It is never on a command line.
int setHaToken()
{
    const bool tty = isatty(STDIN_FILENO);
    termios before{};
    if (tty) {
        tcgetattr(STDIN_FILENO, &before);
        termios quiet = before;
        quiet.c_lflag &= ~ECHO;
        tcsetattr(STDIN_FILENO, TCSANOW, &quiet);
    }
    fprintf(stderr, "Home Assistant token: ");
    QTextStream in(stdin);
    const QString token = in.readLine().trimmed();
    if (tty) {
        tcsetattr(STDIN_FILENO, TCSANOW, &before);
        fprintf(stderr, "\n");
    }
    if (token.isEmpty()) {
        fprintf(stderr, "No token given; nothing stored.\n");
        return 1;
    }
    QString error;
    if (!writeHaToken(token, &error)) {
        fprintf(stderr, "Could not store the token: %s\n", qPrintable(error));
        return 1;
    }
    fprintf(stderr, "Stored in KWallet.\n");
    return 0;
}

// The one app. Started normally, it lives in the tray with the panel. Started again with --editor,
// the running app opens the editor instead of a second copy starting: one process, one panel.
int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Sensorlane"));
    QApplication::setQuitOnLastWindowClosed(false);  // the tray keeps the app running

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Sensorlane: sensors on a panel. Runs in the tray."));
    parser.addHelpOption();
    parser.addOption({QStringLiteral("set-ha-token"), QStringLiteral("store the Home Assistant token in KWallet (asks for it, without echo)")});
    parser.addOption({QStringLiteral("list-screens"), QStringLiteral("print the screens and exit")});
    parser.addOption({QStringLiteral("list-sensors"), QStringLiteral("print the sensor catalogue and exit")});
    parser.addOption({QStringLiteral("render-once"), QStringLiteral("render the profile to this PNG and exit"), QStringLiteral("file")});
    parser.addOption({QStringLiteral("editor"), QStringLiteral("open the editor (in the running app, if there is one)")});
    parser.addPositionalArgument(QStringLiteral("profile"), QStringLiteral("profile file for the panel (default: the last one)"));
    parser.process(app);

    if (parser.isSet(QStringLiteral("set-ha-token")))
        return setHaToken();
    if (parser.isSet(QStringLiteral("list-screens")))
        return listScreens();
    if (parser.isSet(QStringLiteral("list-sensors")))
        return listSensors();
    const QString profileArg = parser.positionalArguments().value(0);
    if (parser.isSet(QStringLiteral("render-once")))
        return renderOnce(parser.value(QStringLiteral("render-once")), profileArg.isEmpty() ? defaultProfilePath() : profileArg);

    // A running app: pass the request on and leave.
    const QString serverName = QStringLiteral("sensorlane-app");
    QLocalSocket probe;
    probe.connectToServer(serverName);
    if (probe.waitForConnected(300)) {
        const QString request = parser.isSet(QStringLiteral("editor"))
                                    ? QStringLiteral("editor\t%1").arg(profileArg)
                                    : QStringLiteral("show");
        probe.write((request + QLatin1Char('\n')).toUtf8());
        probe.waitForBytesWritten(1000);
        return 0;
    }
    QLocalServer::removeServer(serverName);

    // The panel's profile: the one given, else the last one used, else the bundled demo.
    QString path = profileArg.isEmpty() ? loadPanelProfilePath() : QFileInfo(profileArg).absoluteFilePath();
    Profile profile;
    QStringList errors;
    if (path.isEmpty() || !loadProfile(path, profile, errors)) {
        if (!path.isEmpty())
            fprintf(stderr, "%s; showing the default profile\n", qPrintable(errors.join(QLatin1String("; "))));
        path = defaultProfilePath();
        errors.clear();
        if (!loadProfile(path, profile, errors)) {
            fprintf(stderr, "%s\n", qPrintable(errors.join(QLatin1String("; "))));
            return 1;
        }
    }

    AppController controller;
    controller.setProfile(profile, path);

    QLocalServer server;
    server.listen(serverName);
    QObject::connect(&server, &QLocalServer::newConnection, &controller, [&server, &controller] {
        QLocalSocket *client = server.nextPendingConnection();
        QObject::connect(client, &QLocalSocket::readyRead, client, [client, &controller] {
            const QStringList parts = QString::fromUtf8(client->readAll()).trimmed().split(QLatin1Char('\t'));
            if (parts.value(0) == QLatin1String("editor")) {
                const QString file = parts.value(1);
                if (file.isEmpty())
                    controller.openEditor();
                else
                    controller.openEditor(QFileInfo(file).absoluteFilePath());
            } else {
                controller.setPanelVisible(true);
            }
            client->disconnectFromServer();
        });
    });

    if (parser.isSet(QStringLiteral("editor")))
        controller.openEditor();
    return app.exec();
}
