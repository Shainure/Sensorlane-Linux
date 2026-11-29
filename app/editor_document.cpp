// SPDX-License-Identifier: GPL-3.0-or-later
#include "editor_document.h"

#include "profile.h"

#include <QHash>
#include <QUndoCommand>

// Swaps the profile between two states. The first redo is skipped: the change is already in place
// when the command is pushed.
class ProfileCommand : public QUndoCommand
{
public:
    ProfileCommand(Document *doc, Profile before, Profile after, const QString &label, int mergeId = -1)
        : QUndoCommand(label), m_doc(doc), m_before(std::move(before)), m_after(std::move(after)), m_mergeId(mergeId)
    {
    }
    int id() const override { return m_mergeId; }
    bool mergeWith(const QUndoCommand *other) override
    {
        // Whole-profile snapshots: keeping this command's "before" and the other's "after" is exact.
        const auto *o = static_cast<const ProfileCommand *>(other);
        if (m_mergeId < 0 || o->m_mergeId != m_mergeId)
            return false;
        m_after = o->m_after;
        return true;
    }
    void undo() override { m_doc->setProfileQuiet(m_before); }
    void redo() override
    {
        if (m_first) {
            m_first = false;
            return;
        }
        m_doc->setProfileQuiet(m_after);
    }

private:
    Document *m_doc;
    Profile m_before;
    Profile m_after;
    bool m_first = true;
    int m_mergeId;
};

Document::Document(Profile profile, QObject *parent)
    : QObject(parent), m_profile(std::move(profile))
{
}

void Document::setProfileQuiet(const Profile &profile)
{
    m_profile = profile;
    emit changed();
}

void Document::apply(const Profile &next, const QString &label, const QString &mergeKey)
{
    Profile before = m_profile;
    m_profile = next;
    const int mergeId = mergeKey.isEmpty() ? -1 : int(qHash(mergeKey) & 0x7fffffff);
    m_undo.push(new ProfileCommand(this, std::move(before), next, label, mergeId));
    emit changed();
}

void Document::beginEdit()
{
    m_snapshot = m_profile;
}

void Document::endEdit(const QString &label)
{
    // A drag that changed nothing is not an undo step.
    if (profileToJson(m_snapshot) != profileToJson(m_profile))
        m_undo.push(new ProfileCommand(this, m_snapshot, m_profile, label));
    else
        m_profile = m_snapshot;
    m_snapshot = Profile();
    emit changed();
}

void Document::preview(const Profile &next)
{
    m_profile = next;
    emit changed();
}
