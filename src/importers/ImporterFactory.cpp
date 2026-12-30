#include "ImporterFactory.h"

#include "importers/dvdprofiler/DvdProfilerBackupImporter.h"
#include "importers/dvdprofiler/DvdProfilerXmlImporter.h"

#include <QFile>

namespace xyz {

std::unique_ptr<Importer> createImporterFor(const QString& path,
                                            const QString& imagesDirectory)
{
    QFile f(path);
    const QByteArray head = f.open(QIODevice::ReadOnly) ? f.read(64) : QByteArray();
    if (DvdProfilerBackupImporter::looksLikeBackup(head)
        || path.endsWith(QLatin1String(".dpb"), Qt::CaseInsensitive))
        return std::make_unique<DvdProfilerBackupImporter>();
    return std::make_unique<DvdProfilerXmlImporter>(imagesDirectory);
}

} // namespace xyz
