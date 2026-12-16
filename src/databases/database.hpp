#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "columnar.hpp"
#include "domain/entry.hpp"
#include "filtering/filterProcessor.hpp"
#include "io/file_types.hpp"
#include "protocol/entry_messages.hpp"
#include "schema/field.hpp"

namespace anime::storage {

	using anime::domain::IndexStructure;
	using anime::domain::LookupStructure;
	using anime::filtering::filterProcessor;
	using anime::filtering::FilterRequest;
	using anime::protocol::Update;
	using anime::schema::FieldInfo;
	using anime::storage::helpers::UnsignedInteger;

	using namespace anime::storage::columnar;


	template <typename Id, typename Row> struct DatabaseState {
		size_t rowCount = 0;
		Id nextId{};
		std::vector<Column> columns;
		std::unordered_map<Id, size_t> idMap;
		LookupStructure lookupTables;
	};

	// Metadata is made up of of two primary sections, FieldInfo, and row specific ptrs
	template <typename Id, typename Row, typename Metadata, typename External> class DatabaseView {
	private:
		DatabaseState<Id, Row>& _state;
		const Metadata& _metadata;
		const std::unordered_map<std::string, External&> _externals; // External will be a variant of pointers to any related/needed external databases, in the case of Entries the variant must include Groups
		const std::unordered_map<std::string_view,size_t> _metadataFields; //Gets derived from metadata

		PartialMap _columnMap;
		std::unordered_map<std::string, size_t> _fieldNames;

	public:
		using IdType = Id;
		DatabaseView(DatabaseState<Id, Row>& state, const Metadata& metadata) : _state(state), _metadata(metadata) {
			_fieldNames.reserve(_metadata.size());

			for (auto&& [index, field] : std::views::enumerate(_metadata)) {
				_fieldNames.emplace(
					field.info.name,
					static_cast<size_t>(index));
			}
		}

		// Main File I/O
		void load(const std::filesystem::path& file);
		void save(const std::filesystem::path& file);

		// Read Handlers
		void section(const SectionHeader& header);
		void schema(const SectionHeader& section, const SchemaData& schema);
		void record(const SectionHeader& section, const RecordData& record, const SchemaData& schema);
		void table(const SectionHeader& section, const std::string& table);

		// Write Handlers
		FileHeader getHeader(FileType type) const;
		SectionHeader getSection(FileType type, size_t index) const;
		SectionHeader getSection() const;
		SchemaData getSchema(FileType type, size_t index) const;
		SchemaData getSchema() const;
		RecordData getRecord(FileType type, size_t schemaIndex, size_t recordIndex) const;
		RecordData getTableRecord(FileType type, size_t sectionIndex, size_t rowIndex);
		Id getId(size_t index) const;
		size_t getFieldIndex(std::string_view fieldName) const;

		// Database Mutations
		Id add(const Row& row);
		std::vector<Id> add(std::span<const Row> rows);
		void update(const std::span<const Update> updates);
		void deleteRecords(const Id& id);
		void deleteRecords(const std::span<const Id> ids);

		// Database Queries
		inline size_t getSize() const {
			return _state.rowCount;
		}
		bool contains(const Id& id) const;
		Row get(const Id& id) const;
		std::vector<Row> get(const std::span<const Id> ids) const;
		std::vector<Id> filter(const FilterRequest& filters) const;
		std::vector<Id> search(std::string_view term) const;

		// Field Mutations
		void setField(Id id, size_t fieldIndex, const RecordField& value);
		void addtoField(Id id, size_t fieldIndex, const RecordField& value);
		void removeFieldValue(Id id, size_t fieldIndex, const RecordField& value);
		void clearField(Id id, size_t fieldIndex);
		template<UnsignedInteger U>
		void append_rank(Numeric<std::uint32_t>& column, U value);
		template<typename T, typename U>
		void append_rank(T& column, U value);

		// Field Queries
		inline size_t getFieldCount() const {
			return _metadata.size();
		}
		inline FieldInfo getFieldInfo(size_t index) const {
			return _metadata[index].info;
		}
		RecordField getField(Id id, size_t index) const;
		RecordField getField(Id id, std::string_view fieldName) const;

		// Validation Handlers
		bool validateIds() const;
		bool validateRanks() const;
		bool validateTitles() const;
		bool validateRanges() const;
		bool validateReferences() const;
		bool validateExternal(const External& external) const;
	};
} // namespace anime::storage

#include "database.tpp"
