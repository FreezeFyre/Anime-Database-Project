#pragma once

#include <concepts>
#include <type_traits>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include <array>
#include <stdexcept>
#include <optional>
#include <span>

namespace anime::storage {

inline constexpr std::string_view MAGIC_REFERENCE = "ADP0";
inline constexpr uint32_t FILE_PROCESS_VERSION = 1002;

enum class FileType : uint8_t {
	HEADER_DATABASE,
	HEADER_TABLE
};
inline FileType STR_TO_FTYPE(const std::string& str) {
	if (str == "0") return FileType::HEADER_DATABASE;
	else if (str == "1") return FileType::HEADER_TABLE;
	else throw std::invalid_argument("Invalid file type string: " + str);
}
struct FileHeader {
	std::string magic;
	uint32_t version;
	FileType type;
	uint32_t sectionCount;
};


enum class SectionType : uint8_t {
	SECTION_DATABASE_RECORDS,
	SECTION_TAG_LOOKUP
};
inline SectionType STR_TO_STYPE(const std::string& str) {
	if (str == "0") return SectionType::SECTION_DATABASE_RECORDS;
	else if (str == "1") return SectionType::SECTION_TAG_LOOKUP;
	else throw std::invalid_argument("Invalid section type string: " + str);
}
struct SectionHeader {
	SectionType type;
	std::string title;
	uint32_t recordCount;
	uint32_t fieldCount;
	bool hasSchema;
};

enum class DataType : uint8_t {
	BOOL,
	U8,
	U16,
	U32,
	U64,
	STR,
	VECU8,
	VECU16,
	VECU32,
	VECU64,
	BITMASKU8,
	BITMASKU16,
	BITMASKU32,
	BITMASKU64,
	BITMASKU128,
	BITMASKU256,
	UNKNOWN
};

struct SchemaField {
	enum class DataType : uint8_t {
		BOOL,
		U8,
		U16,
		U32,
		U64,
		STR,
		VECU8,
		VECU16,
		VECU32,
		VECU64,
		BITMASKU8,
		BITMASKU16,
		BITMASKU32,
		BITMASKU64,
		BITMASKU128,
		BITMASKU256,
 		UNKNOWN
	};
	enum class FilterMode : uint8_t {
		FM_NONE,
		FM_RANGE,
		FM_MULTI_VALUE,
		FM_RMV, // Range and Multi Value
		FM_UNKNOWN
	};
	std::string name;
	DataType type;
	FilterMode mode;
};

using SchemaData = std::vector<SchemaField>;

using RecordField = std::variant<
	std::monostate,
	bool,
	std::string,
	std::uint8_t,
	std::uint16_t,
	std::uint32_t,
	std::uint64_t,
	//std::array<std::uint64_t, 2>, skip for now
	//std::array<std::uint64_t, 4>, skip for now
	std::vector<std::uint8_t>,
	std::vector<std::uint16_t>,
	std::vector<std::uint32_t>,
	std::vector<std::uint64_t>
>;


template <typename T> requires std::constructible_from<RecordField, const T&>
RecordField make_record_field(const std::optional<T>& input) {
	if (input) {
		return *input;
	}
	return std::monostate{};
}
template <typename T> requires std::constructible_from<RecordField, std::vector<std::remove_cv_t<T>>>
RecordField make_record_field(std::span<T> input) {
	using Element = std::remove_cv_t<T>;
	return std::vector<Element>(input.begin(), input.end());
}
inline RecordField make_record_field(std::span<const char> input) {
	return std::string(input.begin(),input.end());
}
template <typename T> requires std::constructible_from<RecordField, const T&>
RecordField make_record_field(const T& input) {
	return input;
}
template <typename T>
RecordField make_record_field(const T&) {
	throw std::invalid_argument("Unsupported RecordField input type.");
}

using RecordData = std::vector<RecordField>;
using PartialRecord = std::vector<std::optional<RecordField>>;

using IndexMap = std::vector<size_t>;
using PartialMap = std::vector<std::optional<size_t>>;


} // namespace anime::storage
