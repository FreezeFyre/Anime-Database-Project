#include "columnar.hpp"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

namespace anime::storage::columnar {

	using anime::schema::FieldInfo;

	Column construct(const FieldInfo& field) {
		/*
		 * Dosnt support bitsets at the moment, will need to add the ability to check reference tables size
		 * then select the correct bitset for the size, bitsets should not exceed 128(256 if field is densly populated
		 * across rows) choosing bitmask vs packed list is hard as you must also consider the speed of comparison
		 *
		 * formula for bytes used by list = O + V + T
		 * where O is the offset size in bytes, V is the validity size in bytes, T is the average tags per row
		 *
		 * using uint32_t is more than enough for offset uint32_t = 4 bytes
		 */
		switch (field.type) {
			case anime::storage::schemaField::dataType::BOOL: {
				return Bitmap{.validity = field.nullability ? std::optional<std::vector<bool>>{std::vector<bool>{}}
				                                            : std::nullopt};
			}
			case anime::storage::schemaField::dataType::STR: {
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
				return Vector<std::uint8_t>{};
			}
			case anime::storage::schemaField::dataType::VECU16: {
				return Vector<std::uint16_t>{};
			}
			case anime::storage::schemaField::dataType::VECU32: {
				return Vector<std::uint32_t>{};
			}
			case anime::storage::schemaField::dataType::VECU64: {
				return Vector<std::uint64_t>{};
			}
			default:
				throw std::runtime_error(" Invalid data type in metadata! ");
		}
	}

} // namespace anime::storage::columnar
