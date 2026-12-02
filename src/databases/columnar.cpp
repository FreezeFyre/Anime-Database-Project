#include "columnar.hpp"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

namespace anime::storage::columnar {

	using anime::schema::FieldInfo;

	Column construct(const FieldInfo& field) {
		switch (field.type) {
			case anime::storage::schemaField::dataType::BOOL: {
				return Bitmap{.validity = field.nullability ? std::optional<std::vector<bool>>{std::vector<bool>{}}
				                                            : std::nullopt};
			}
			case anime::storage::schemaField::dataType::STR: {
				if (field.nullability) {
					throw std::invalid_argument("Nullable vector/string field '" + field.name + "' is not supported.");
				}

				return Vector<char>{};
			}
			case anime::storage::schemaField::dataType::U8: {
				return Numeric<std::uint8_t>{.validity = field.nullability
				                                             ? std::optional<std::vector<bool>>{std::vector<bool>{}}
				                                             : std::nullopt};
			}
			case anime::storage::schemaField::dataType::U16: {
				return Numeric<std::uint16_t>{.validity = field.nullability
				                                              ? std::optional<std::vector<bool>>{std::vector<bool>{}}
				                                              : std::nullopt};
			}
			case anime::storage::schemaField::dataType::U32: {
				return Numeric<std::uint32_t>{.validity = field.nullability
				                                              ? std::optional<std::vector<bool>>{std::vector<bool>{}}
				                                              : std::nullopt};
			}
			case anime::storage::schemaField::dataType::U64: {
				return Numeric<std::uint64_t>{.validity = field.nullability
				                                              ? std::optional<std::vector<bool>>{std::vector<bool>{}}
				                                              : std::nullopt};
			}
			case anime::storage::schemaField::dataType::VECU8: {
				if (field.nullability) {
					throw std::invalid_argument("Nullable vector/string field '" + field.name + "' is not supported.");
				}

				return Vector<std::uint8_t>{};
			}
			case anime::storage::schemaField::dataType::VECU16: {
				if (field.nullability) {
					throw std::invalid_argument("Nullable vector/string field '" + field.name + "' is not supported.");
				}

				return Vector<std::uint16_t>{};
			}
			case anime::storage::schemaField::dataType::VECU32: {
				if (field.nullability) {
					throw std::invalid_argument("Nullable vector/string field '" + field.name + "' is not supported.");
				}

				return Vector<std::uint32_t>{};
			}
			case anime::storage::schemaField::dataType::VECU64: {
				if (field.nullability) {
					throw std::invalid_argument("Nullable vector/string field '" + field.name + "' is not supported.");
				}

				return Vector<std::uint64_t>{};
			}
			case anime::storage::schemaField::dataType::BITMASKU8: {
				return Bitset<std::uint8_t>{.validity = field.nullability
				                                            ? std::optional<std::vector<bool>>{std::vector<bool>{}}
				                                            : std::nullopt};
			}
			case anime::storage::schemaField::dataType::BITMASKU16: {
				return Bitset<std::uint16_t>{.validity = field.nullability
				                                             ? std::optional<std::vector<bool>>{std::vector<bool>{}}
				                                             : std::nullopt};
			}
			case anime::storage::schemaField::dataType::BITMASKU32: {
				return Bitset<std::uint32_t>{.validity = field.nullability
				                                             ? std::optional<std::vector<bool>>{std::vector<bool>{}}
				                                             : std::nullopt};
			}
			case anime::storage::schemaField::dataType::BITMASKU64: {
				return Bitset<std::uint64_t>{.validity = field.nullability
				                                             ? std::optional<std::vector<bool>>{std::vector<bool>{}}
				                                             : std::nullopt};
			}
			case anime::storage::schemaField::dataType::BITMASKU128: {
				return Bitset<std::array<std::uint64_t, 2>>{.validity = field.nullability
				                                                            ? std::optional<std::vector<bool>>{std::vector<bool>{}}
				                                                            : std::nullopt};
			}
			case anime::storage::schemaField::dataType::BITMASKU256: {
				return Bitset<std::array<std::uint64_t, 4>>{.validity = field.nullability
				                                                            ? std::optional<std::vector<bool>>{std::vector<bool>{}}
				                                                            : std::nullopt};
			}
			default:
				throw std::runtime_error(" Invalid data type in metadata! ");
		}
	}

} // namespace anime::storage::columnar
