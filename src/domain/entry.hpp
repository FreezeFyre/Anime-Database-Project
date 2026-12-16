#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>
#include <stdexcept>

#include "domain/types.hpp"
#include "schema/field.hpp"

namespace anime::domain {

using anime::schema::FIELD_PRESENCE;
using anime::schema::VALUE_REFERENCE_TYPE;
using anime::schema::UPDATE_OPERATION;
using anime::schema::Bound;
using anime::schema::FieldInfo;
using anime::schema::UNIQUENESS;
using anime::schema::EDIT_POLICY;
using anime::storage::SchemaField;
using anime::domain::GroupId;

struct Entry {
	EntryId id = 0;
	std::uint32_t rank = 0;
	std::string title = "";
	std::string alt_title = "";
	std::uint8_t format = 0;
	std::uint8_t status = 0;
	std::vector<std::uint8_t> genres = {};
	std::vector<std::uint8_t> channels = {};
	std::vector<std::uint8_t> audios = {};
	std::vector<std::uint8_t> subtitles = {};
	std::uint8_t fan_service = 0;
	std::uint16_t episode_count = 0;
	std::uint32_t min_runtime = 0;
	std::vector<std::uint32_t> characters = {};
	GroupId ip_group = 0;
};

using IndexStructure = std::unordered_map<std::string, std::unordered_map<LookupId, std::vector<EntryId>>>;
using LookupStructure = std::unordered_map<std::string, std::vector<std::string>>;

using memPTR = std::variant<
	std::uint8_t Entry::*,
	std::uint16_t Entry::*,
	std::uint32_t Entry::*,
	std::uint64_t Entry::*,
	std::string Entry::*,
	bool Entry::*,
	std::vector<std::uint8_t> Entry::*,
	std::vector<std::uint32_t> Entry::*
>;

struct EntryField {
	FieldInfo info;
	memPTR ptr;
};

// This Provides the Meta Data for each field in the Entry for use in other processes
inline const std::array<EntryField, 15> entryMetadata = { {
	{{"id",             SchemaField::DataType::U32,     SchemaField::FilterMode::FM_NONE,         FIELD_PRESENCE::REQUIRED,       VALUE_REFERENCE_TYPE::NONE,         std::nullopt, ""          , UNIQUENESS::ALL_VALUES, EDIT_POLICY::INTERNAL_ONLY}, &Entry::id,           },
	{{"rank",           SchemaField::DataType::U32,     SchemaField::FilterMode::FM_RMV,          FIELD_PRESENCE::REQUIRED,       VALUE_REFERENCE_TYPE::NONE,         std::nullopt, ""          , UNIQUENESS::NON_ZERO, EDIT_POLICY::EDITABLE}, &Entry::rank,         },
	{{"title",          SchemaField::DataType::STR,     SchemaField::FilterMode::FM_NONE,         FIELD_PRESENCE::REQUIRED,       VALUE_REFERENCE_TYPE::NONE,         std::nullopt, ""          , UNIQUENESS::NON_ZERO, EDIT_POLICY::EDITABLE}, &Entry::title,        },
	{{"alt_title",      SchemaField::DataType::STR,     SchemaField::FilterMode::FM_NONE,         FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::NONE,         std::nullopt, ""          , UNIQUENESS::NONE, EDIT_POLICY::EDITABLE}, &Entry::alt_title,    },
	{{"format",         SchemaField::DataType::U8,      SchemaField::FilterMode::FM_MULTI_VALUE,  FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::LOOKUP_TABLE, std::nullopt, "format"    , UNIQUENESS::NONE, EDIT_POLICY::EDITABLE}, &Entry::format,       },
	{{"status",         SchemaField::DataType::U8,      SchemaField::FilterMode::FM_MULTI_VALUE,  FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::LOOKUP_TABLE, std::nullopt, "status"    , UNIQUENESS::NONE, EDIT_POLICY::EDITABLE}, &Entry::status,       },
	{{"genres",         SchemaField::DataType::VECU8,   SchemaField::FilterMode::FM_MULTI_VALUE,  FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::LOOKUP_TABLE, std::nullopt, "genres"    , UNIQUENESS::NONE, EDIT_POLICY::EDITABLE}, &Entry::genres,       },
	{{"channels",       SchemaField::DataType::VECU8,   SchemaField::FilterMode::FM_MULTI_VALUE,  FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::LOOKUP_TABLE, std::nullopt, "channels"  , UNIQUENESS::NONE, EDIT_POLICY::EDITABLE}, &Entry::channels,     },
	{{"audios",         SchemaField::DataType::VECU8,   SchemaField::FilterMode::FM_MULTI_VALUE,  FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::LOOKUP_TABLE, std::nullopt, "audios"    , UNIQUENESS::NONE, EDIT_POLICY::EDITABLE}, &Entry::audios,       },
	{{"subtitles",      SchemaField::DataType::VECU8,   SchemaField::FilterMode::FM_MULTI_VALUE,  FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::LOOKUP_TABLE, std::nullopt, "subtitles" , UNIQUENESS::NONE, EDIT_POLICY::EDITABLE}, &Entry::subtitles,    },
	{{"fan_service",    SchemaField::DataType::U8,      SchemaField::FilterMode::FM_RANGE,        FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::BOUNDS,       Bound{0, 10}, ""          , UNIQUENESS::NONE, EDIT_POLICY::EDITABLE}, &Entry::fan_service,  },
	{{"episode_count",  SchemaField::DataType::U16,      SchemaField::FilterMode::FM_RANGE,        FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::NONE,         std::nullopt, ""          , UNIQUENESS::NONE, EDIT_POLICY::EDITABLE}, &Entry::episode_count,},
	{{"min_runtime",    SchemaField::DataType::U32,     SchemaField::FilterMode::FM_RANGE,        FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::NONE,         std::nullopt, ""          , UNIQUENESS::NONE, EDIT_POLICY::EDITABLE}, &Entry::min_runtime,  },
	{{"characters",     SchemaField::DataType::VECU32,  SchemaField::FilterMode::FM_MULTI_VALUE,  FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::NONE,         std::nullopt, ""          , UNIQUENESS::NONE, EDIT_POLICY::EDITABLE}, &Entry::characters,   },
	{{"ip_group",       SchemaField::DataType::U32,      SchemaField::FilterMode::FM_MULTI_VALUE,  FIELD_PRESENCE::REQUIRED, VALUE_REFERENCE_TYPE::FOREIGN_RECORD,         std::nullopt, "groups"          , UNIQUENESS::NONE, EDIT_POLICY::INTERNAL_ONLY}, &Entry::ip_group,     }
} };


inline const std::unordered_map<std::string, size_t> entryFieldNames = [] {
	std::unordered_map<std::string, size_t> result;
	for (size_t i = 0; i < entryMetadata.size(); ++i) result.emplace(entryMetadata[i].info.name, i);
	return result;
}();

/*
This provides us with the index of EntryMeta that corresponds to the current index field in SchemaData,
ie, SchemaData[0] = fieldMap[0]

prevents errors caused by schema and EntryMeta field order differences
*/

} // namespace anime::domain

