#include "columnar.hpp"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

namespace anime::storage::columnar {

	using anime::schema::FieldInfo;

	Column construct(const FieldInfo& field) {
		switch (field.type) {
			case anime::storage::SchemaField::DataType::BOOL: {
				return Bitmap{field.nullability};
			}
			case anime::storage::SchemaField::DataType::STR: {
				if (field.nullability) {
					throw std::invalid_argument("Nullable vector/string field '" + field.name + "' is not supported.");
				}

				return Vector<char>{};
			}
			case anime::storage::SchemaField::DataType::U8: {
				return Numeric<std::uint8_t>{field.nullability};
			}
			case anime::storage::SchemaField::DataType::U16: {
				return Numeric<std::uint16_t>{field.nullability};
			}
			case anime::storage::SchemaField::DataType::U32: {
				return Numeric<std::uint32_t>{field.nullability};
			}
			case anime::storage::SchemaField::DataType::U64: {
				return Numeric<std::uint64_t>{field.nullability};
			}
			case anime::storage::SchemaField::DataType::VECU8: {
				if (field.nullability) {
					throw std::invalid_argument("Nullable vector/string field '" + field.name + "' is not supported.");
				}

				return Vector<std::uint8_t>{};
			}
			case anime::storage::SchemaField::DataType::VECU16: {
				if (field.nullability) {
					throw std::invalid_argument("Nullable vector/string field '" + field.name + "' is not supported.");
				}

				return Vector<std::uint16_t>{};
			}
			case anime::storage::SchemaField::DataType::VECU32: {
				if (field.nullability) {
					throw std::invalid_argument("Nullable vector/string field '" + field.name + "' is not supported.");
				}

				return Vector<std::uint32_t>{};
			}
			case anime::storage::SchemaField::DataType::VECU64: {
				if (field.nullability) {
					throw std::invalid_argument("Nullable vector/string field '" + field.name + "' is not supported.");
				}

				return Vector<std::uint64_t>{};
			}
			case anime::storage::SchemaField::DataType::BITMASKU8: {
				return Bitset<std::uint8_t>{field.nullability};
			}
			case anime::storage::SchemaField::DataType::BITMASKU16: {
				return Bitset<std::uint16_t>{field.nullability};
			}
			case anime::storage::SchemaField::DataType::BITMASKU32: {
				return Bitset<std::uint32_t>{field.nullability};
			}
			case anime::storage::SchemaField::DataType::BITMASKU64: {
				return Bitset<std::uint64_t>{field.nullability};
			}
			case anime::storage::SchemaField::DataType::BITMASKU128: {
				return Bitset<std::array<std::uint64_t, 2>>{field.nullability};
			}
			case anime::storage::SchemaField::DataType::BITMASKU256: {
				return Bitset<std::array<std::uint64_t, 4>>{field.nullability};
			}
			default:
				throw std::runtime_error(" Invalid data type in metadata! ");
		}
	}

} // namespace anime::storage::columnar
