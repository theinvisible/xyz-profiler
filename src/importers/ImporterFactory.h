#pragma once

#include "importers/Importer.h"

#include <memory>

namespace xyz {

// Picks the importer for a file by looking at its content, not its name.
// `imagesDirectory` only matters for formats that reference covers as files.
// Never null: anything that is not a DVD Profiler backup is handed to the XML
// importer, whose error message then tells the user what is wrong.
std::unique_ptr<Importer> createImporterFor(const QString& path,
                                            const QString& imagesDirectory);

} // namespace xyz
