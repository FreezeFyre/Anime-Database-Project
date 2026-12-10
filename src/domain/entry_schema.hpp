#pragma once

#include "domain/entry.hpp"

namespace anime::domain {
std::vector<size_t> validateEntrySchema(const anime::storage::SchemaData& schema);
} // namespace anime::domain
