#pragma once

#include <algorithm>
#include <ranges>
#include <unordered_map>
#include <unordered_set>

#include "database_ops.hpp"
#include "schema/field.hpp"
#include "columnar.hpp"

namespace anime::storage::validation {

	using anime::storage::helpers::always_false_v;
	using anime::storage::helpers::checkedConvert;
	using anime::storage::helpers::is_vector;
	using anime::storage::helpers::is_vector_v;
	using anime::storage::helpers::UnsignedInteger;
	using anime::storage::helpers::UnsignedVector;

	using anime::schema::Bound;
	using anime::schema::EDIT_POLICY;
	using anime::schema::FIELD_PRESENCE;
	using anime::schema::FieldInfo;
	using anime::schema::UNIQUENESS;
	using anime::schema::UPDATE_OPERATION;
	using anime::schema::VALUE_REFERENCE_TYPE;
	using anime::storage::RecordData;
	using anime::storage::SchemaField;
	using anime::storage::columnar::Scalar;
	using anime::storage::columnar::Numeric;
	using anime::storage::columnar::Bitset;
	using anime::storage::columnar::Bitmap;
	using anime::storage::columnar::Vector;


	enum class VALIDATION_SCOPE : uint8_t {
		ALL, // Checks all validation scopes
		ALL_LOCAL,
		IDS,                 // checks exclusivness of IDs and index tables
		RANKS,               // checks continuity of ranks
		TITLES,              // checks exclusiveness of titles
		RANGES,              // checks that scalar fields are within valid ranges
		REFERENCES,          // checks that fields exist or are in range of their reference
		EXTERNAL_REFERENCES, // Used with overloaded func. ex(check that entry group is in groupDB)
		UNIQUENESS           // checks metadata-declared uniqueness
	};

	template <typename Database, typename External>
	concept ValidatableDatabase = requires(const Database& database, const External& external) {
		{ database.validateUniqueness() } -> std::same_as<bool>;
		{ database.validateIds() } -> std::same_as<bool>;
		{ database.validateRanks() } -> std::same_as<bool>;
		{ database.validateTitles() } -> std::same_as<bool>;
		{ database.validateRanges() } -> std::same_as<bool>;
		{ database.validateReferences() } -> std::same_as<bool>;
		{ database.validateExternal(external) } -> std::same_as<bool>;
	};

	// Primarily Post Validation after a Operation
	// Validates a database in memory using a input scope
	template <typename Database>
	bool validate(const Database& database, VALIDATION_SCOPE scope) {
		switch (scope) {
			case VALIDATION_SCOPE::ALL: {
				throw std::runtime_error(" Validation scope ALL requires external reference in arguments. ");
				break;
			}
			case VALIDATION_SCOPE::ALL_LOCAL: {
				return database.validateUniqueness() && database.validateIds() && database.validateRanks() &&
				       database.validateTitles() && database.validateRanges() && database.validateReferences();
			}
			case VALIDATION_SCOPE::UNIQUENESS: {
				return database.validateUniqueness();
			}
			case VALIDATION_SCOPE::IDS: {
				return database.validateIds();
			}
			case VALIDATION_SCOPE::RANKS: {
				return database.validateRanks();
			}
			case VALIDATION_SCOPE::TITLES: {
				return database.validateTitles();
			}
			case VALIDATION_SCOPE::RANGES: {
				return database.validateRanges();
			}
			case VALIDATION_SCOPE::REFERENCES: {
				return database.validateReferences();
			}
			case VALIDATION_SCOPE::EXTERNAL_REFERENCES: {
				throw std::runtime_error(
				    " Validation scope EXTERNAL_REFERENCES requires external reference in arguments. ");
				break;
			}
			default:
				throw std::runtime_error(" Invalid Validation Scope. ");
		}
		return false;
	}
	// Validates a database in memory using a input scope
	template <typename Database, typename External>
	bool validate(const Database& database, VALIDATION_SCOPE scope, const External& external) {
		switch (scope) {
			case VALIDATION_SCOPE::ALL: {
				return validate(database, VALIDATION_SCOPE::ALL_LOCAL) && database.validateExternal(external);
			}
			case VALIDATION_SCOPE::ALL_LOCAL: {
				return validate(database, scope);
			}
			case VALIDATION_SCOPE::UNIQUENESS: {
				return validate(database, scope);
			}
			case VALIDATION_SCOPE::IDS: {
				return validate(database, scope);
			}
			case VALIDATION_SCOPE::RANKS: {
				return validate(database, scope);
			}
			case VALIDATION_SCOPE::TITLES: {
				return validate(database, scope);
			}
			case VALIDATION_SCOPE::RANGES: {
				return validate(database, scope);
			}
			case VALIDATION_SCOPE::REFERENCES: {
				return validate(database, scope);
			}
			case VALIDATION_SCOPE::EXTERNAL_REFERENCES: {
				return database.validateExternal(external);
			}
			default:
				throw std::runtime_error(" Invalid Validation Scope. ");
		}
		return false;
	}
	template <std::ranges::input_range Records, typename MemberPointer>
	bool validateIds(Records&& records, MemberPointer idField) {
		using IdType = std::remove_cvref_t<std::invoke_result_t<MemberPointer&, std::ranges::range_reference_t<Records>>>;
		std::unordered_set<IdType> seen;
		for (const auto& record : records) {
			if (!seen.insert(record.*idField).second) {
				return false;
			}
		}
		return true;
	}
	template <typename T>
	bool validateIds(const Numeric<T>& column) {
		if (column.size() <= 0) {
			return true;
		}
		std::unordered_set<T> seen;
		for (const auto& field : column) {
			if (!field || !seen.insert(*field).second) {
				return false;
			}
		}
		return true;
	}
	template <typename T>
	bool validateIds(const T& column) {
		throw std::runtime_error("Invalid column type.");
	}
	template <std::ranges::input_range Records, typename MemberPointer>
	bool validateRanks(Records&& records, MemberPointer rankField) {
		using RankType = std::remove_cvref_t<std::invoke_result_t<MemberPointer&, std::ranges::range_reference_t<Records>>>;
		auto non_zero = records | std::views::transform([rankField](const auto& record) { return record.*rankField; }) | std::views::filter([](RankType rank) { return rank != 0; });
		std::vector<RankType> ranks(non_zero.begin(), non_zero.end());
		if (ranks.empty()) {
			return true;
		}
		std::ranges::sort(ranks);
		if (ranks[0] == 1) {
			for (size_t i = 1; i < ranks.size(); ++i) {
				RankType diff = ranks[i] - ranks[i - 1];
				if (diff != 1)
					return false;
			}
		} else {
			return false;
		}
		return true;
	}
	template <typename T>
	bool validateRanks(const Numeric<T>& column) {
		// Let N be the amount of 0 or null values,
		// Let K be the number of non-zero valid values,
		// A non repeating set should be size = column.size() - N,
		if (column.size() <= 0) {
			return true;
		}
		std::unordered_set<T> seen;
		auto non_zero = column | std::views::filter([&](const std::optional<T>& it) {
			if (!it) {
				return false;
			} else
				return *it > 0;
		});
		const size_t k = std::ranges::distance(non_zero);
		seen.reserve(k);
		if (k == 0) {
			return true;
		}
		for (const auto& value : non_zero) {
			if (*value > k || !seen.insert(*value).second) {
				return false;
			}
		}
		return true;
	}
	template <typename T>
	bool validateRanks(const T& column) {
		throw std::runtime_error("Invalid column type.");
	}
	template <std::ranges::input_range Records, typename MemberPointer>
	bool validateTitles(Records&& records, MemberPointer titleField) {
		std::unordered_set<std::string> seen;
		for (const auto& record : records) {
			if (!(record.*titleField).empty()) {
				if (!seen.insert(record.*titleField).second) {
					return false;
				}
			}
		}
		return true;
	}
	inline bool validateTitles(const Vector<char>& column, UNIQUENESS policy) { // need to use policy
		std::unordered_set<std::string_view> seen;
		for (const auto field : column) {
			if (field.empty()) {
				continue;
			} else if (!seen.insert(std::string_view(field)).second){
				return false;
			}
		}
		return true;
	}
	template <typename T>
	bool validateTitles(const T& column, UNIQUENESS policy) {
		throw std::runtime_error("Invalid column type.");
	}

	template <std::ranges::input_range Records, typename MemberPointer>
	bool validateRanges(Records&& records, MemberPointer rangedField, const Bound& bounds) {
		using FieldType = std::remove_cvref_t<std::invoke_result_t<MemberPointer, std::ranges::range_value_t<Records>>>;
		if constexpr (UnsignedInteger<FieldType>) {
			for (const auto& record : records) {
				if (record.*rangedField > bounds.upper || record.*rangedField < bounds.lower) {
					return false;
				}
			}
		} else
			throw std::runtime_error(" Field with bounds must be a unsigned integer. ");
		return true;
	}
	template <typename T>
	bool validateRanges(const Numeric<T>& column, const Bound& bound) {
		for (const auto& field : column) {
			if (field && (*field > bound.upper || *field < bound.lower)) {
				return false;
			}
		}
		return true;
	}
	template <typename T>
	bool validateRanges(const T&, const Bound&) {
		throw std::runtime_error("Invalid column type.");
	}
	template <std::ranges::input_range Records, typename MemberPointer>
	bool validateReferences(Records&& records, MemberPointer field, const std::vector<std::string>& lookupTable) {
		using FieldType = std::remove_cvref_t<std::invoke_result_t<MemberPointer&, std::ranges::range_reference_t<Records>>>;
		if constexpr (UnsignedInteger<FieldType>) {
			for (const auto& record : records) {
				if (record.*field >= lookupTable.size()) {
					return false;
				}
			}
		} else if constexpr (UnsignedVector<FieldType>) {
			for (const auto& record : records) {
				for (const auto& val : record.*field) {
					if (val >= lookupTable.size()) {
						return false;
					}
				}
			}
		} else {
			throw std::runtime_error(" Invalid field type for a reference table. ");
		}
		return true;
	}
	template<typename T>
	bool validateReferences(const Vector<T>& column, size_t tableSize) {
		for (const auto& field : column) {
			for (const auto& element : field) {
				if (element >= tableSize) {
					return false;
				}
			}
		}
		return true;
	}
	template <typename T>
	bool validateReferences(const Numeric<T>& column, size_t tableSize) {
		for (const auto& field : column) {
			if (field && *field >= tableSize) {
				return false;
			}
		}
		return true;
	}
	template <UnsignedInteger T>
	bool validateReferences(const Bitset<T>& column, size_t tableSize) {
		size_t size = sizeof(T) * CHAR_BIT;
		for (const auto& field : column) {
			if (field && std::bit_width(*field) >= tableSize) {
				return false;
			}
		}
		return true;
	}
	template <typename T>
	bool validateReferences(const T&, size_t) {
		throw std::runtime_error("Invalid column type.");
	}
	template <std::ranges::input_range Records, typename MemberPointer, typename Exists>
	bool validateExternal(Records&& records, MemberPointer field, Exists exists) {
		using FieldType = std::remove_cvref_t<std::invoke_result_t<MemberPointer&, std::ranges::range_reference_t<Records>>>;
		if constexpr (UnsignedInteger<FieldType>) {
			for (const auto& record : records) {
				if (!exists(record.*field)) {
					return false;
				}
			}
		} else if constexpr (UnsignedVector<FieldType>) {
			for (const auto& record : records) {
				for (const auto& val : record.*field) {
					if (!exists(val)) {
						return false;
					}
				}
			}
		} else {
			throw std::runtime_error(" Invalid field type for a reference table. ");
		}
		return true;
	}
	template <typename T, typename Exists>
	bool validateExternal(const Vector<T>& column, Exists exists) {
		for (const auto& field : column) {
			for (const auto& element : field) {
				if (!exists(element)) {
					return false;
				}
			}
		}
		return true;
	}
	template <typename T, typename Exists>
	bool validateExternal(const Numeric<T>& column, Exists exists) {
		for (const auto& field : column) {
			if (field && !exists(*field)) {
				return false;
			}
		}
		return true;
	}
	template <typename T, typename Exists>
	bool validateExternal(const T&, Exists) {
		throw std::runtime_error("Invalid column type.");
	}
	template <typename T>
	bool valudateUniqueness(const Scalar<T>& column, const T& value, UNIQUENESS policy, std::optional<size_t> excludedRow = std::nullopt) {
		switch (policy) {
			case UNIQUENESS::NONE:
				return true;
			case UNIQUENESS::NON_ZERO:
				if (value == T{}) {
					return true;
				}
				break;
			case UNIQUENESS::ALL_VALUES:
				break;
			default:
				throw std::runtime_error("Invalid uniqueness type.");
		}
		for (size_t i = 0; i < column.row_count(); ++i) {
			if (excludedRow && i == *excludedRow) {
				continue;
			}
			const auto current = column[i];
			// Null rows have no scalar value to conflict with this nonnull candidate.
			if (current && *current == value) {
				return false;
			}
		}
		return true;
	}
	template <typename T>
	bool valudateUniqueness(const Vector<T>& column, const T& value, UNIQUENESS policy, std::optional<size_t> excludedRow = std::nullopt) {
		switch (policy) {
			case UNIQUENESS::NONE: {
				return true;
			}
			case UNIQUENESS::NON_ZERO: {
				return true;
			}
			case UNIQUENESS::ALL_VALUES: {
				return true;
			}
			default:
				throw std::runtime_error(" Invalid Uniqueness type. ");
		}
	}
	// Checks a proposed record before insertion or replacement.
	template <typename Rows, typename Record, typename Metadata>
	void validateUniqueness(Rows& rows, const Record& candidate, const Metadata& metadata, const Record* replaced = nullptr) {
		// TODO: Check each field using its FieldInfo::uniqueness policy.
		// NONE permits duplicates; ALL_VALUES includes zero/empty values;
		// NON_ZERO excludes numeric zero and empty strings.
		// Compare candidate values against the same fields in stored records,
		// excluding replaced when updating an existing record.
		// Include INTERNAL_ONLY fields in these checks when loading stored data.
		// Throw an error naming the conflicting field before committing the candidate.
	}

	template <typename Rows, typename Metadata>
	bool validateUniqueness(Rows& rows, const Metadata& metadata) {
		// TODO: Validate all stored records using each field's uniqueness policy.
		// Ignore NONE fields; allow repeated zero/empty values only for NON_ZERO.
		// Check uniqueness across records, independently of vector element deduplication.
		// Return false on a duplicate and true when the collection satisfies every rule.
		return true; // Placeholder: uniqueness validation is not implemented yet.
	}

	inline void validateEditPolicy(const FieldInfo& info) {
		if (info.editPolicy == EDIT_POLICY::INTERNAL_ONLY)
			throw std::runtime_error("Field is internal-only: " + info.name);
	}

	// Primarily pre/input validation
	// Helpers for validating unsigned RecordField alternatives.
	template <std::unsigned_integral T>
	    requires(!std::same_as<T, bool>)
	void validateVectorElement(const FieldInfo& fieldInfo, const T& value) {
		switch (fieldInfo.type) {
			case SchemaField::DataType::VECU8: {
				if (!std::in_range<std::uint8_t>(value)) {
					throw std::runtime_error(" Value to large for field, max value is: " + std::to_string(std::numeric_limits<std::uint8_t>::max()) + ", Got:" + std::to_string(value));
				}
				break;
			}
			case SchemaField::DataType::VECU16: {
				if (!std::in_range<std::uint16_t>(value)) {
					throw std::runtime_error(" Value to large for field, max value is: " + std::to_string(std::numeric_limits<std::uint16_t>::max()) + ", Got:" + std::to_string(value));
				}
				break;
			}
			case SchemaField::DataType::VECU32: {
				if (!std::in_range<std::uint32_t>(value)) {
					throw std::runtime_error(" Value to large for field, max value is: " + std::to_string(std::numeric_limits<std::uint32_t>::max()) + ", Got:" + std::to_string(value));
				}
				break;
			}
			case SchemaField::DataType::VECU64: {
				if (!std::in_range<std::uint64_t>(value)) {
					throw std::runtime_error(" Value to large for field, max value is: " + std::to_string(std::numeric_limits<std::uint64_t>::max()) + ", Got:" + std::to_string(value));
				}
				break;
			}
			default:
				throw std::runtime_error(" Invalid unsigned integer type. ");
		}
	}
	// Overloads for validating RecordField alternatives and the variant itself.
	template <std::unsigned_integral T>
	    requires(!std::same_as<T, bool>)
	void validateField(const FieldInfo& fieldInfo, const T& value) {
		if (fieldInfo.type == SchemaField::DataType::VECU8 || fieldInfo.type == SchemaField::DataType::VECU16 ||
		    fieldInfo.type == SchemaField::DataType::VECU32 || fieldInfo.type == SchemaField::DataType::VECU64) {
			validateVectorElement(fieldInfo, value);
			return;
		}
		switch (fieldInfo.type) {
			case SchemaField::DataType::U8: {
				if (!std::in_range<std::uint8_t>(value)) {
					throw std::runtime_error(" Value to large for field, max value is: " + std::to_string(std::numeric_limits<std::uint8_t>::max()) + ", Got:" + std::to_string(value));
				}
				break;
			}
			case SchemaField::DataType::U16: {
				if (!std::in_range<std::uint16_t>(value)) {
					throw std::runtime_error(" Value to large for field, max value is: " + std::to_string(std::numeric_limits<std::uint16_t>::max()) + ", Got:" + std::to_string(value));
				}
				break;
			}
			case SchemaField::DataType::U32: {
				if (!std::in_range<std::uint32_t>(value)) {
					throw std::runtime_error(" Value to large for field, max value is: " + std::to_string(std::numeric_limits<std::uint32_t>::max()) + ", Got:" + std::to_string(value));
				}
				break;
			}
			case SchemaField::DataType::U64: {
				if (!std::in_range<std::uint64_t>(value)) {
					throw std::runtime_error(" Value to large for field, max value is: " + std::to_string(std::numeric_limits<std::uint64_t>::max()) + ", Got:" + std::to_string(value));
				}
				break;
			}
			default:
				throw std::runtime_error(" Invalid unsigned integer type. ");
		}
		switch (fieldInfo.reference) {
			case VALUE_REFERENCE_TYPE::LOOKUP_TABLE: {
				break;
			}
			case VALUE_REFERENCE_TYPE::BOUNDS: {
				if (!fieldInfo.bounds.has_value()) {
					throw std::runtime_error("Missing bounds for range field: " + fieldInfo.name);
				}
				if (value < fieldInfo.bounds->lower || value > fieldInfo.bounds->upper) {
					throw std::runtime_error("Value for field \"" + fieldInfo.name + "\" out of specified range.");
				}
				break;
			}
			case VALUE_REFERENCE_TYPE::FOREIGN_RECORD: {
				break;
			}
			case VALUE_REFERENCE_TYPE::NONE: {
				break;
			}
			default:
				throw std::runtime_error("Unknown value reference type for field: " + fieldInfo.name);
		}
	}
	template <std::unsigned_integral T>
	    requires(!std::same_as<T, bool>)
	void validateField(const FieldInfo& fieldInfo, const std::vector<T>& value) {
		if (value.empty()) {
			return;
		}

		auto max = std::max_element(value.begin(), value.end());
		auto max_value = *max;
		size_t index = std::distance(value.begin(), max);
		try {
			validateVectorElement(fieldInfo, max_value);
		} catch (const std::exception& e) {
			throw std::runtime_error(std::string(e.what()) + ", at input vector index: " + std::to_string(index));
		}
	}
	inline void validateField(const FieldInfo& fieldInfo, bool value) {
		if (fieldInfo.type != SchemaField::DataType::BOOL) {
			throw std::runtime_error(" Field does not expect a boolean value. ");
		}
	}
	inline void validateField(const FieldInfo& fieldInfo, const std::string& value) {
		if (fieldInfo.type != SchemaField::DataType::STR) {
			throw std::runtime_error(" Field does not expect a string value. ");
		}
	}
	inline void validateField(const FieldInfo& fieldInfo, const std::monostate value) {
		return;
	}
	inline void validateField(const FieldInfo& fieldInfo, const RecordField& record) {
		std::visit([&](const auto& value) { validateField(fieldInfo, value); }, record);
	}

	template <typename Metadata>
	inline PartialMap validateSchema(const Metadata& metadata, const std::unordered_map<std::string, size_t>& fields, const SchemaData& schema) {
		std::unordered_set<std::string> found;
		PartialMap result(metadata.size());

		for (const auto&& [i,field] : std::views::enumerate(schema)) {
			const auto it = fields.find(field.name);
			if (it != fields.end()) {
				result[it->second] = i;
			} else {
				throw std::out_of_range("Schema field: " + field.name + " does not exist in metadata. ");
			}
			auto [p1, inserted] = found.insert(field.name);
			if (!inserted) {
				throw std::runtime_error("Duplicate schema field: " + field.name);
			}
			const FieldInfo& info = metadata[it->second].info;
			if (field.type != info.type) {
				throw std::runtime_error("Schema type does not match metadata type. ");
			}
		}

		for (const auto&& [i, field] : std::views::enumerate(result)) {
			if (!field && metadata[i].info.presence == FIELD_PRESENCE::REQUIRED) {
				throw std::runtime_error("Missing required metadata field '" + metadata[i].info.name + "' at index " + std::to_string(i));
			}
		}
		return result;
	}
}

