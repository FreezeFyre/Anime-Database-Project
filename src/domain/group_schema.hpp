#pragma once

#include "domain/group.hpp"

namespace anime::domain {
std::vector<size_t> validateGroupSchema(const anime::storage::SchemaData& schema);
} // namespace anime::domain
