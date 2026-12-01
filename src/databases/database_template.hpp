#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <filesystem>
#include <memory>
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
	using anime::filtering::filterProcessor;
	using anime::filtering::FilterRequest;
	using anime::protocol::Update;
	using anime::schema::FieldInfo;
	using namespace anime::storage::columnar;

	// Metadata is made up of of two primary sections, FieldInfo, and row specific ptrs
	template <typename Id, typename Row, typename Metadata> class Database {
	private:
		struct State {
			size_t rowCount;
			Id nextId;
			std::vector<Column> columns;
			std::unordered_map<Id, size_t> idMap;
		};

		std::array<State, 3> states; // Triple buffer
		std::atomic<std::shared_ptr<State>> committedState;
		std::atomic<std::shared_ptr<State>> workingState;

		const Metadata& metadata;
		std::vector<size_t> fieldMap;
		std::unordered_map<std::string, size_t> fieldNames;

	public:
		// Main File I/O
		void load(const std::filesystem::path& file);
		void save(const std::filesystem::path& file);

		// Read Handlers
		void section(const sectionHeader& header);
		void schema(const sectionHeader& section, const schemaData& schema);
		void record(const sectionHeader& section, const recordData& record, const schemaData& schema);
		void table(const sectionHeader& section, const std::string& table);

		// Write Handlers
		fileHeader getHeader(fileType type) const;
		sectionHeader getSection(fileType type, size_t index) const;
		sectionHeader getSection() const;
		schemaData getSchema(fileType type, size_t index) const;
		schemaData getSchema() const;
		recordData getRecord(fileType type, size_t schemaIndex, size_t recordIndex) const;
		recordData getTableRecord(fileType type, size_t sectionIndex, size_t rowIndex);
		Id getId(size_t index) const;
		size_t getFieldIndex(std::string_view fieldName) const;

		// Database Mutations
		Id add(const Row& row);
		std::vector<Id> add(const std::vector<Row>& row);
		void update(const std::vector<Update>& updates);
		void deleteRecords(const Id& id);
		void deleteRecords(const std::vector<Id>& ids);
		void apply();

		// Database Queries
		bool contains(const Id& id) const;
		Row get(const Id& id) const;
		std::vector<Row> get(const std::vector<Id>& ids) const;
		std::vector<Id> filter(const FilterRequest& filters) const;
		std::vector<Id> search(std::string_view term) const;

		// Field Mutations
		void setField(Row& row, size_t fieldIndex, const recordField& value);
		void setField(Id id, size_t fieldIndex, const recordField& value);
		void addtoField(Row& row, size_t fieldIndex, const recordField& value);
		void addtoField(Id id, size_t fieldIndex, const recordField& value);
		void removeFieldValue(Row& row, size_t fieldIndex, const recordField& value);
		void removeFieldValue(Id id, size_t fieldIndex, const recordField& value);
		void clearField(Row& row, size_t fieldIndex);
		void clearField(Id id, size_t fieldIndex);

		// Field Queries
		recordField getField(Id id, size_t index) const;
		recordField getField(Id id, std::string_view fieldName) const;

		// Validation Handlers
		bool validateIds() const;
		bool validateRanks() const;
		bool validateTitles() const;
		bool validateRanges() const;
		bool validateReferences() const;
		template <typename T> bool validateExternal(const T& external) const;
	};
} // namespace anime::storage
