#pragma once

#include "database.hpp"


#include <chrono>
#include <format>
#include <limits>
#include <variant>

#include <domain/types.hpp>
#include <io/fileHandling.hpp>
#include <io/file_types.hpp>
#include <schema/field.hpp>

#include "database_ops.hpp"
#include "validation.hpp"


namespace anime::storage {
	using namespace anime::domain;
	using namespace anime::filtering;
	using namespace anime::schema;
	using namespace anime::storage::validation;
	using namespace anime::storage::operators;
	using namespace anime::storage::columnar;

	using anime::storage::helpers::is_vector_v;
	using anime::storage::helpers::UnsignedInteger;
	using anime::storage::columnar::helpers::to_column;
	using anime::storage::columnar::helpers::read_to;



	// Main File I/O
	template <typename Id, typename Row, typename Metadata, typename External>
	void DatabaseView<Id, Row, Metadata, External>::load(const std::filesystem::path& file) {
		try {
			fileProcessor().readFile(file, *this, FileType::HEADER_DATABASE);// need to re-work filetyping
		} catch (const std::exception& e) {
			throw std::runtime_error(" Error Loading Database" + std::string(e.what()));
		}
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	void DatabaseView<Id, Row, Metadata, External>::save(const std::filesystem::path& file) {
		try {
			fileProcessor().saveFile(file, *this, FileType::HEADER_DATABASE);
		} catch (const std::exception& e) {
			throw std::runtime_error(" Error Saving Database" + std::string(e.what()));
		}
	}



	// Read Handlers
	template <typename Id, typename Row, typename Metadata, typename External>
	void DatabaseView<Id, Row, Metadata, External>::section(const SectionHeader& header) {

	}
	template <typename Id, typename Row, typename Metadata, typename External>
	void DatabaseView<Id, Row, Metadata, External>::schema(const SectionHeader& section, const SchemaData& schema) {
		if (section.fieldCount != schema.size()) {
			throw std::runtime_error("Schema size and the declared length contradict.");
		}
		_columnMap = validateSchema(_metadata, _fieldNames, schema);
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	void DatabaseView<Id, Row, Metadata, External>::record(const SectionHeader& section, const RecordData& record, const SchemaData& schema) {
		for (const auto& [i, columns] : std::views::enumerate(_state.columns)) {
			if (!_columnMap[i]) { continue; }

			const size_t index = *_columnMap[i];

			const FieldInfo& fieldInfo = _metadata[i].info;
			if (std::holds_alternative<std::monostate>(record[index])) {
				if (fieldInfo.presence == FIELD_PRESENCE::REQUIRED) {
					throw std::runtime_error("Missing required field: " + fieldInfo.name + " at index: " + std::to_string(index));
				} else {
					continue;
				}
			}

			std::visit([&](const auto& value, auto& column) {
				validateField(fieldInfo, value);
				validateUniqueness(column, value, fieldInfo.uniqueness);
				using Value = std::remove_cvref_t<decltype(value)>;

				if constexpr (std::same_as<Value, Id>) {
					if (fieldInfo.name == "id") {
						_state.idMap[value] = column.row_count();
					}
				}

				to_column(column, value);
			}, record[index],columns);
		}
		_state.rowCount++;
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	void DatabaseView<Id, Row, Metadata, External>::table(const SectionHeader& section, const std::string& table) {

	}



	// Write Handlers
	template <typename Id, typename Row, typename Metadata, typename External>
	FileHeader DatabaseView<Id, Row, Metadata, External>::getHeader(FileType type) const {
		switch (type) {
			case FileType::HEADER_DATABASE:
				return FileHeader {
					.type = type,
					.sectionCount = 1
				};
			case FileType::HEADER_TABLE:
				break;
			default:
				throw std::runtime_error("Unknown file type for header: " + std::to_string(static_cast<int>(type)));
		}
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	SectionHeader DatabaseView<Id, Row, Metadata, External>::getSection(FileType type, size_t index) const {
		return getSection();
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	SectionHeader DatabaseView<Id, Row, Metadata, External>::getSection() const {
		return SectionHeader {
			.type = SectionType::SECTION_DATABASE_RECORDS,
			.title = "DATA",
			.recordCount = static_cast<std::uint32_t>(_state.rowCount),
			.fieldCount = _metadata.size(),
			.hasSchema = true
		};
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	SchemaData DatabaseView<Id, Row, Metadata, External>::getSchema(FileType type, size_t index) const {
		return getSchema();
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	SchemaData DatabaseView<Id, Row, Metadata, External>::getSchema() const {
		return _metadata | std::views::transform([&](const auto& field) {
			return SchemaField {
				.name = field.info.name,
				.type = field.info.type,
				.mode = field.info.mode
			};
		}) | std::ranges::to<SchemaData>();
		
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	RecordData DatabaseView<Id, Row, Metadata, External>::getRecord(FileType type, size_t schemaIndex, size_t recordIndex) const {
		const auto& id = getId(recordIndex);
		return _metadata | std::views::enumerate | std::views::transform([&](const auto& pair)->RecordField {
			auto [index, field] = pair;
			return getField(id,index);
		}) | std::ranges::to<RecordData>();
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	RecordData DatabaseView<Id, Row, Metadata, External>::getTableRecord(FileType type, size_t sectionIndex, size_t rowIndex) {
		return RecordData();
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	Id DatabaseView<Id, Row, Metadata, External>::getId(size_t index) const {
		if (index >= _state.rowCount) {
			throw std::out_of_range("Row index is out of range when reading an ID.");
		}
		const auto columnIndex = _fieldNames.at("id");
		const auto* column = std::get_if<Numeric<Id>>(&_state.columns.at(columnIndex));
		if (!column || index >= column->row_count()) {
			throw std::runtime_error("Invalid ID column type or row count.");
		}
		const auto value = (*column)[index];
		if (!value) {
			throw std::runtime_error("Stored ID must not be null.");
		}
		return *value;
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	size_t DatabaseView<Id, Row, Metadata, External>::getFieldIndex(std::string_view fieldName) const {
		return _fieldNames.at(std::string(fieldName));
	}


	// Database Mutations
	template <typename Id, typename Row, typename Metadata, typename External>
	Id DatabaseView<Id, Row, Metadata, External>::add(const Row& row) {
		Id result =  _state.nextId;
		for (auto&& [i, field] : std::views::enumerate(_metadata)) {
			std::visit([&](const auto& memberPtr, auto& column) {
				const FieldInfo& info = field.info;
				const auto& value = row.*memberPtr;

				validateField(info, value);
				validateUniqueness(column, value, info.uniqueness);

				if (info.name == "id") {
					to_column(column, result);
					_state.idMap[result] = _state.rowCount;
					_state.nextId++;
				} else if (info.name == "rank") {
					append_rank(column, value);
				} else
					to_column(column, value);

			}, field.ptr, _state.columns[i]);
		}
		_state.rowCount++;
		return result;
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	std::vector<Id> DatabaseView<Id, Row, Metadata, External>::add(std::span<const Row> rows) {
		// Should most likely buffer by field for batched column mutations
		// for now:
		return rows | std::views::transform([&](const auto& row) { return add(row); }) | std::ranges::to<std::vector<Id>>();
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	void DatabaseView<Id, Row, Metadata, External>::update(const std::span<const Update> updates) {
		for (const Update& update : updates) {
			if (!_state.idMap.contains(update.id)) {
				throw std::out_of_range("Target row is does not exist.");
			}
			if (update.fieldIndex >= _metadata.size()) {
				throw std::out_of_range("Target field is out of bounds.");
			}
			// Need to add metadata driven rank changes potentially

			switch (update.operation) {
				case UPDATE_OPERATION::SET_FIELD: {
					setField(update.id, update.fieldIndex, update.value);
					break;
				}
				case UPDATE_OPERATION::CLEAR_FIELD: {
					clearField(update.id, update.fieldIndex);
					break;
				}
				case UPDATE_OPERATION::ADD_VALUE: {
					addtoField(update.id, update.fieldIndex, update.value);
					break;
				}
				case UPDATE_OPERATION::REMOVE_VALUE: {
					removeFieldValue(update.id, update.fieldIndex, update.value);
					break;
				}
				default:
					throw std::runtime_error("Unkown update operation.");
			}
		}
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	void DatabaseView<Id, Row, Metadata, External>::deleteRecords(const Id& id) {
		const auto columnIndex = _fieldNames.at("id");
		const auto* column = std::get_if<Numeric<Id>>(&_state.columns.at(columnIndex));
		if (!column) {
			throw std::runtime_error("Invalid ID column type.");
		}

		const size_t& rowIndex = _state.idMap.at(id);
		for (auto& column_v : _state.columns) {
			std::visit([&](auto& column) {
				column.erase_row(rowIndex);
			}, column_v);
		}

		_state.rowCount = column->row_count();
		_state.idMap = *column | std::views::enumerate | std::views::transform([&](auto&& pair) {
			const auto& [index, value] = pair;
			if (!value) {
				throw std::runtime_error("Stored ID must not be null.");
			}
			return std::pair<Id, size_t>{
				*value, static_cast<size_t>(index)
			};
		}) | std::ranges::to<std::unordered_map>();

		assert(_state.idMap.size() == column->row_count());

	}
	template <typename Id, typename Row, typename Metadata, typename External>
	void DatabaseView<Id, Row, Metadata, External>::deleteRecords(const std::span<const Id> ids) {
		const std::vector<size_t> rowIndices = ids | std::views::transform([&](const auto& id) -> size_t { return _state.idMap.at(id); }) | std::ranges::to<std::vector<size_t>>();

		const auto columnIndex = _fieldNames.at("id");
		const auto* column = std::get_if<Numeric<Id>>(&_state.columns.at(columnIndex));
		if (!column) {
			throw std::runtime_error("Invalid ID column type.");
		}

		for (auto& column_v : _state.columns) {
			std::visit([&](auto& column) {
				column.erase_rows(rowIndices);
			}, column_v);
		}

		_state.rowCount = column->row_count();
		_state.idMap = *column | std::views::enumerate | std::views::transform([&](auto&& pair) {
			const auto& [index, value] = pair;
			if (!value) {
				throw std::runtime_error("Stored ID must not be null.");
			}
			return std::pair<Id, size_t>{
				*value, static_cast<size_t>(index)
			};
		}) | std::ranges::to<std::unordered_map>();

		assert(_state.idMap.size() == column->row_count());
	}



	// Database Queries
	template <typename Id, typename Row, typename Metadata, typename External>
	bool DatabaseView<Id, Row, Metadata, External>::contains(const Id& id) const {
		return _state.idMap.contains(id);
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	Row DatabaseView<Id, Row, Metadata, External>::get(const Id& id) const {
		const size_t rowIndex = _state.idMap.at(id);
		Row result;
		for (auto&& [i, field] : std::views::enumerate(_metadata)) {
			std::visit([&](const auto& memberPtr,const auto& column) {
				const FieldInfo& info = field.info;

				read_to(result.*memberPtr, column, rowIndex);
			
			}, field.ptr, _state.columns[i]);
		}
		return result;
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	std::vector<Row> DatabaseView<Id, Row, Metadata, External>::get(const std::span<const Id> ids) const {
		// Most likely will want to start with looped singular get but replace with batched column gets
		// for now:
		
		return ids | std::views::transform([&](const auto& id) { return get(id); }) | std::ranges::to<std::vector<Row>>();
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	std::vector<Id> DatabaseView<Id, Row, Metadata, External>::filter(const FilterRequest& filters) const {
		return filterProcessor().query(filters, *this);
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	std::vector<Id> DatabaseView<Id, Row, Metadata, External>::search(std::string_view term) const {
		return std::vector<Id>();
	}



	// Field Mutations
	template <typename Id, typename Row, typename Metadata, typename External>
	void DatabaseView<Id, Row, Metadata, External>::setField(Id id, size_t fieldIndex, const RecordField& value) {
		const FieldInfo& info = _metadata.at(fieldIndex).info;
		validateEditPolicy(info);
		std::visit([&](auto& column, const auto& input) {
			validateField(info, input);
			columnar::helpers::setField(column, input, _state.idMap.at(id));
		},_state.columns[fieldIndex], value);
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	void DatabaseView<Id, Row, Metadata, External>::addtoField(Id id, size_t fieldIndex, const RecordField& value) {
		const FieldInfo& info = _metadata[fieldIndex].info;
		validateEditPolicy(info);
		std::visit([&](auto& column, const auto& input) {
			validateField(info, input);
			columnar::helpers::addToField(column, input, _state.idMap.at(id));
		}, _state.columns[fieldIndex], value);
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	void DatabaseView<Id, Row, Metadata, External>::removeFieldValue(Id id, size_t fieldIndex, const RecordField& value) {
		const FieldInfo& info = _metadata[fieldIndex].info;
		validateEditPolicy(info);
		std::visit([&](auto& column, const auto& input) {
			validateField(info, input);
			columnar::helpers::removeFieldValue(column, input, _state.idMap.at(id));
		}, _state.columns[fieldIndex], value);
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	void DatabaseView<Id, Row, Metadata, External>::clearField(Id id, size_t fieldIndex) {
		const FieldInfo& info = _metadata[fieldIndex].info;
		validateEditPolicy(info);
		std::visit([&](auto& column) { // Need saftey checking
			columnar::helpers::clearField(column, _state.idMap.at(id));
		}, _state.columns[fieldIndex]);
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	RecordField DatabaseView<Id, Row, Metadata, External>::getField(Id id, size_t index) const {
		return std::visit([&](const auto& column) -> RecordField {
			const auto& rowIndex = _state.idMap.at(id);
			return make_record_field(column[rowIndex]);
		}, _state.columns[index]);
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	RecordField DatabaseView<Id, Row, Metadata, External>::getField(Id id, std::string_view fieldName) const {
		return getField(id,_fieldNames.at(std::string(fieldName)));
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	template <UnsignedInteger U>
	void DatabaseView<Id, Row, Metadata, External>::append_rank(Numeric<std::uint32_t>& column, U value) {
		const auto rank = anime::storage::helpers::checkedConvert<std::uint32_t>(value);
		if (rank > 0) {
			for (size_t i = 0; i < column.row_count(); i++) {
				const auto current = column[i].read();
				if (!current || *current < rank) {
					continue;
				}
				if (*current == (std::numeric_limits<std::uint32_t>::max)()) {
					throw std::overflow_error("Cannot shift a rank beyond uint32_t maximum.");
				}
				column[i] = *current + std::uint32_t{1};
			}
		}
		column.append_row(rank);
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	template <typename T, typename U>
	void DatabaseView<Id, Row, Metadata, External>::append_rank(T& column, U value) {
		throw std::runtime_error("Incompatible types and column.");
	}

	// Validation Handlers
	template <typename Id, typename Row, typename Metadata, typename External>
	bool DatabaseView<Id, Row, Metadata, External>::validateIds() const {
		return std::visit([](const auto& column) {
			return validation::validateIds(column);
		}, _state.columns.at(_fieldNames.at("id")));
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	bool DatabaseView<Id, Row, Metadata, External>::validateRanks() const {
		return std::visit([](const auto& column) {
			return validation::validateRanks(column);
		}, _state.columns.at(_fieldNames.at("rank")));
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	bool DatabaseView<Id, Row, Metadata, External>::validateTitles() const {
		auto fieldIndex = _fieldNames.at("title");
		const FieldInfo& info = _metadata[fieldIndex].info;
		return std::visit([&](const auto& column) {
			return validation::validateTitles(column, info.uniqueness);
		}, _state.columns[fieldIndex]);
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	bool DatabaseView<Id, Row, Metadata, External>::validateRanges() const {
		for (const auto& [index, field] : std::views::enumerate(_metadata)) {
			const FieldInfo& info = field.info;
			if (!info.bounds) {
				continue;
			}

			const bool valid = std::visit([&](const auto& column) {
				return validation::validateRanges(column, *info.bounds);
			}, _state.columns.at(index));

			if (!valid) {
				return false;
			}
		}
		return true;
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	bool DatabaseView<Id, Row, Metadata, External>::validateReferences() const {
		for (const auto& [index, field] : std::views::enumerate(_metadata)) {
			const FieldInfo& info = field.info;
			if (info.reference != VALUE_REFERENCE_TYPE::LOOKUP_TABLE) {
				continue;
			}

			const size_t tableSize = _state.lookupTables.at(info.referenceTarget).size();

			const bool valid = std::visit([&](const auto& column) {
				return validation::validateReferences(column, tableSize);
			}, _state.columns.at(index));

			if (!valid) {
				return false;
			}
		}
		return true;
	}
	template <typename Id, typename Row, typename Metadata, typename External>
	bool DatabaseView<Id, Row, Metadata, External>::validateExternal(const External& external) const { // Expects a std::unordered_map<std::string, std::variant<std::reference_wrapper<const ...>>>
		for (const auto& [index, field] : std::views::enumerate(_metadata)) {
			const FieldInfo& info = field.info;
			if (info.reference != VALUE_REFERENCE_TYPE::FOREIGN_RECORD) {
				continue;
			}

			const auto& target = external.at(info.referenceTarget);

			const bool valid = std::visit( [&](const auto& column, const auto& reference) {
					return validation::validateExternal(column, [&reference](auto id) {
						return reference.get().contains(id);
					});
				}, _state.columns.at(index), target);

			if (!valid) {
				return false;
			}
		}
		return true;
	}

} // namespace anime::storage
