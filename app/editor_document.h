// SPDX-License-Identifier: GPL-3.0-or-later
// The profile being edited, with its undo history. Every change goes through apply() or a
// begin/end pair, so it can be undone and redone. Also keeps the file it came from.
#pragma once

#include "profile.h"

#include <QObject>
#include <QString>
#include <QUndoStack>

class Document : public QObject
{
    Q_OBJECT

public:
    explicit Document(Profile profile, QObject *parent = nullptr);

    const Profile &profile() const { return m_profile; }
    QUndoStack *undoStack() { return &m_undo; }

    // One undoable change: replaces the profile with `next`, labelled `label` in the undo menu.
    // With a mergeKey, consecutive changes with the same key are one undo step (typing, nudging).
    void apply(const Profile &next, const QString &label, const QString &mergeKey = QString());

    // A change that is made over several events (a drag): begin remembers the profile, end
    // makes it one undo step if anything changed.
    void beginEdit();
    void endEdit(const QString &label);
    // Changes the profile for display only, without an undo step (used during a drag).
    void preview(const Profile &next);

    QString path() const { return m_path; }
    void setPath(const QString &path) { m_path = path; }
    bool isDirty() const { return !m_undo.isClean(); }
    void markSaved() { m_undo.setClean(); }

signals:
    void changed();  // the profile changed: by an edit, an undo or a redo

private:
    friend class ProfileCommand;
    void setProfileQuiet(const Profile &profile);

    Profile m_profile;
    Profile m_snapshot;
    QUndoStack m_undo;
    QString m_path;
};
