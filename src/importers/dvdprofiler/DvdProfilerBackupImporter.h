#pragma once

#include "importers/Importer.h"

class QByteArray;

namespace xyz {

// Importer for DVD Profiler 4 database backups (*.dpb, "File > Backup").
//
// Unlike the XML export, a backup is one self-contained file: it carries every
// profile *and* all cover scans. The format is undocumented; it was worked out
// from a real backup and checked field by field against the XML export of the
// same collection. The layout is described at the top of the .cpp file.
//
// Fields whose meaning could not be confirmed are never dropped silently: they
// surface as Result::notes, which the import preview shows to the user.
class DvdProfilerBackupImporter final : public Importer {
public:
    QString id() const override { return QStringLiteral("dvdprofiler-backup"); }
    QString displayName() const override { return QStringLiteral("DVD Profiler 4 backup (*.dpb)"); }
    QStringList filePatterns() const override { return {QStringLiteral("*.dpb")}; }

    Result importFile(const QString& path) override;

    // Lower-level entry point: the complete contents of a .dpb file.
    Result importData(const QByteArray& file);

    // True when `head` (the first bytes of a file) looks like a backup.
    static bool looksLikeBackup(const QByteArray& head);
};

} // namespace xyz
