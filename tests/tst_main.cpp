// SPDX-License-Identifier: GPL-3.0-or-later
// Runs every test group. Each group is its own QObject in its own file.
#include <QGuiApplication>
#include <QtTest>

int runSensorTests(int argc, char **argv);
int runProfileTests(int argc, char **argv);
int runRendererTests(int argc, char **argv);
int runEditTests(int argc, char **argv);
int runUndoTests(int argc, char **argv);
int runHaTests(int argc, char **argv);

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    int failures = 0;
    failures += runSensorTests(argc, argv) != 0;
    failures += runProfileTests(argc, argv) != 0;
    failures += runRendererTests(argc, argv) != 0;
    failures += runEditTests(argc, argv) != 0;
    failures += runUndoTests(argc, argv) != 0;
    failures += runHaTests(argc, argv) != 0;
    return failures == 0 ? 0 : 1;
}
