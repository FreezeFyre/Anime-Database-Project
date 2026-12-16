#include "entry_database.hpp"
// Anime List database implementation.
// Created by Luke Raykovitz on 10/24/25.

#include "database_ops.hpp"
#include "domain/entry_schema.hpp"
#include "validation.hpp"
#include <algorithm>
#include <cctype>
#include <domain/entry.hpp>
#include <domain/types.hpp>
#include <exception>
#include <filtering/filterProcessor.hpp>
#include <io/fileHandling.hpp>
#include <io/file_types.hpp>
#include <iostream>
#include <schema/field.hpp>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "group_database.hpp"
#include <filesystem>
#include <string_view>
#include <unordered_set>
#include <protocol/entry_messages.hpp>

namespace anime::storage {

using namespace anime::domain;
using namespace anime::filtering;
using namespace anime::schema;
using namespace anime::storage::operators;
using anime::storage::validation::validateField;
using anime::storage::helpers::is_vector_v;
using anime::storage::helpers::UnsignedInteger;




//====================================
//				I/O
//====================================
void entryDB::loadEntries(const std::filesystem::path& file) {
	fileProcessor parser;

	try {
		parser.readFile(file, *this, FileType::HEADER_DATABASE);
		constructIdMap(idMap);

	}
	catch (const std::exception& e) {
		std::cerr << "Error Loading Anime Database: " << e.what() << "\n";
		throw std::runtime_error(" Error loading database" + std::string(e.what()));
	}

}
void entryDB::loadLookupTables(const std::filesystem::path& file) {
	fileProcessor parser;

	try {
		parser.readFile(file, *this, FileType::HEADER_TABLE);
		constructTableIndexes(TableIndexes);
	}
	catch (const std::exception& e) {
		std::cerr << "Error Loading Anime Lookup Tables: " << e.what() << "\n";
	}

}
void entryDB::saveEntries(const std::filesystem::path& file) {
	if (!validateUniqueness())
		throw std::runtime_error("Entry uniqueness validation failed before save");
	fileProcessor saver;
	try {
		saver.saveFile(file, *this, FileType::HEADER_DATABASE);
	}
	catch (const std::exception& e) {
		std::cerr << "Error Saving Anime Database: " << e.what() << "\n";
		throw std::runtime_error(" Error saving database" + std::string(e.what()));
	}
}


void entryDB::resolveMemberships(groupDB& groups) {
	using namespace storage::validation;
	if (!validate(*this, VALIDATION_SCOPE::EXTERNAL_REFERENCES, groups)) {
		throw std::runtime_error(" Error trying to validate the existence of external references. ");
	}
	groups.attachMembers(membershipMap);
}
		

//====================================
//			Read Handlers
//====================================
void entryDB::section(const SectionHeader& header) {
	if (header.type == SectionType::SECTION_DATABASE_RECORDS) {
		database.reserve(header.recordCount);
		return;
	}

	if (header.type == SectionType::SECTION_TAG_LOOKUP) {
		try {
			validateTable(header.title);

			auto [it, inserted] = lookupTables.emplace(header.title, std::vector<std::string>{});

			if (!inserted) {
				throw std::runtime_error("Duplicate lookup table section: " + header.title);
			}

			it->second.reserve(header.recordCount);
		}
		catch (const std::exception& e) {
			throw std::runtime_error(
				"Error occurred while validating table \"" + header.title + "\": " + e.what()
			);
		}
	}
}
void entryDB::schema(const SectionHeader& section, const SchemaData& schema) {
	fieldMap.clear();
	fieldMap = anime::domain::validateEntrySchema(schema);
}
void entryDB::record(const SectionHeader& section, const RecordData& record, const SchemaData& schema) {
	using anime::storage::helpers::UnsignedInteger;

	Entry entry{};
	for (size_t i = 0; i < fieldMap.size(); i++) {
		const auto& fieldInfo = entryMetadata[fieldMap[i]].info;

		if (std::holds_alternative<std::monostate>(record[i])) {
			if (fieldInfo.presence == FIELD_PRESENCE::REQUIRED) {
				throw std::runtime_error("Missing required data for field: " + fieldInfo.name + " at index: " + std::to_string(i) + "\n");
			} else { continue; }
		}
		validateField(fieldInfo, record[i]);
		std::visit([&](auto member, const auto& value) {
			using MemberType = std::remove_cvref_t<decltype(entry.*member)>;
			using ValueType = std::remove_cvref_t<decltype(value)>;
			
			if constexpr (std::is_same_v<MemberType, ValueType>) {
				entry.*member = value;
			} else if constexpr (UnsignedInteger<MemberType> && UnsignedInteger<ValueType>) {
				entry.*member = helpers::checkedConvert<MemberType>(value);
			} else {
				throw std::runtime_error("Type mismatch for field '" + fieldInfo.name + "': expected " + typeid(MemberType).name() + ", got " + typeid(ValueType).name());
			}
		}, entryMetadata[fieldMap[i]].ptr, record[i]);

	}

	validation::validateUniqueness(database, entry, entryMetadata);
	if (entry.id >= nextId) {
		nextId = entry.id + 1;
	}
	size_t index = database.size();
	database.emplace_back(std::move(entry));
	idMap.emplace(static_cast<EntryId>(database[index].id), index);
	addMembership(entry.ip_group, entry.id);
}
void entryDB::table(const SectionHeader& section, const std::string& table) {
	auto found = lookupTables.find(section.title);

	if (found == lookupTables.end()) {
		throw std::runtime_error("Lookup table was not initialized: " + section.title);
	}

	found->second.push_back(table);
}



//====================================
//			Write Sources
//====================================
FileHeader entryDB::getHeader(FileType type) {
	FileHeader result;
	result.type = type;

	switch (type) {
		case FileType::HEADER_DATABASE:
			result.sectionCount = 1;
			break;
		case FileType::HEADER_TABLE:
			result.sectionCount = lookupTables.size();
			break;
		default:
			throw std::runtime_error("Unknown file type for header: " + std::to_string(static_cast<int>(type)));
	}
	return result;
}
SectionHeader entryDB::getSection(FileType type, size_t sectionIndex) {
	SectionHeader result;

	result.type = SectionType::SECTION_DATABASE_RECORDS; // Placeholder
	result.title = "ANIME_DATA";
	result.recordCount = database.size();
	result.fieldCount = entryMetadata.size();
	result.hasSchema = true;

	return result;
}
SectionHeader entryDB::getSection() {
	SectionHeader result;

	result.type = SectionType::SECTION_DATABASE_RECORDS; // Placeholder
	result.title = "ANIME_DATA";
	result.recordCount = database.size();
	result.fieldCount = entryMetadata.size();
	result.hasSchema = true;

	return result;
}
SchemaData entryDB::getSchema(FileType type, size_t sectionIndex) {
	SchemaData result;
	SchemaField buffer;

	for (size_t i = 0; i < entryMetadata.size(); i++) {
		buffer.name = entryMetadata[i].info.name;
		buffer.type = entryMetadata[i].info.type;
		buffer.mode = entryMetadata[i].info.mode;

		result.push_back(buffer);
	}

	return result;
}
SchemaData entryDB::getSchema() {
	SchemaData result;
	SchemaField buffer;

	for (size_t i = 0; i < entryMetadata.size(); i++) {
		buffer.name = entryMetadata[i].info.name;
		buffer.type = entryMetadata[i].info.type;
		buffer.mode = entryMetadata[i].info.mode;

		result.push_back(buffer);
	}

	return result;
}
RecordData entryDB::getRecord(FileType type, size_t sectionIndex, size_t recordIndex) {
	RecordData result;

	for (size_t i = 0; i < entryMetadata.size(); i++) {
		RecordField buffer;

		buffer = getField(database[recordIndex].id, i);
		result.push_back(buffer);
	}

	return result;
}
RecordData entryDB::getTableRecord(FileType type, size_t sectionIndex, size_t rowIndex) {
	RecordData result;



	return result;
}



//====================================
//			Operations
//====================================
EntryId entryDB::addEntry(const Entry& entry, const USER_ACCOUNT_ROLE& role) {
	if (role == USER_ACCOUNT_ROLE::VIEWER) {
		throw std::runtime_error("User does not meet account permission level to add entries. \n");
	}

	Entry result = entry;

	for (size_t i = 2; i < entryMetadata.size(); ++i) {
		validateField(entryMetadata[i].info, getFromEntry(result, i));
	}
	// Rank insertion shifts existing ranks, so validate other fields first.
	validation::validateUniqueness(database, result, std::span(entryMetadata).subspan(2));
	result.id = addId();
	if (result.rank > 0)
		rankInsert(result.rank);

	size_t index = database.size();
	database.push_back(result);
	idMap.emplace(static_cast<EntryId>(result.id), index);

	return result.id;
}
std::vector<EntryId> entryDB::updateEntry(const std::vector<EntryUpdate>& updates, const USER_ACCOUNT_ROLE& role) {
	if (role == USER_ACCOUNT_ROLE::VIEWER) {
		throw std::runtime_error("User does not meet account permission level to update entries. \n");
	}

	std::unordered_set<EntryId> set;
	for (const EntryUpdate& update : updates) {
		if (update.fieldIndex >= entryMetadata.size()) {
			throw std::runtime_error("Update field out of bounds");
		}

		auto found = idMap.find(update.id);

		if (found == idMap.end()) {
			std::cerr << "Entry ID " << update.id << " not found for update.\n";
			throw std::runtime_error("Entry ID not found for update: " + std::to_string(update.id));
		}

		size_t index = found->second;
		validation::validateEditPolicy(entryMetadata[update.fieldIndex].info);

		if (update.fieldIndex == 1) {
			throw std::runtime_error("Rank updates are not supported yet.");
		}

		Entry candidate = database[index];
		set.emplace(update.id);
		switch (update.operation) {
			case UPDATE_OPERATION::SET_FIELD: {
				try {
					setField(candidate, update.fieldIndex, update.value);
				} catch (const std::exception& e) {
					std::cerr << "Error Setting Entry" << update.id << "Field: " << update.fieldIndex << ": "
						      << e.what() << ".\n";
					throw; // Rethrow to allow caller to handle as well
				}
				break;
			}
			case UPDATE_OPERATION::CLEAR_FIELD: {
				try {
					clearField(candidate, update.fieldIndex);
				} catch (const std::exception& e) {
					std::cerr << "Error Clearing Entry" << update.id << "Field: " << update.fieldIndex << ": "
						      << e.what() << ".\n";
					throw; // Rethrow to allow caller to handle as well
				}
				break;
			}
			case UPDATE_OPERATION::ADD_VALUE: {
				if (entryMetadata[update.fieldIndex].info.type != SchemaField::DataType::VECU8 and
					entryMetadata[update.fieldIndex].info.type != SchemaField::DataType::VECU32) {
					throw std::runtime_error("Add value only works with vectors");
				}
				try {
					addFieldValue(candidate, update.fieldIndex, update.value);
				} catch (const std::exception& e) {
					std::cerr << "Error adding value to Entry" << update.id << "Field: " << e.what() << ".\n";
					throw; // Rethrow to allow caller to handle as well
				}
				break;
			}
			case UPDATE_OPERATION::REMOVE_VALUE: {
				if (entryMetadata[update.fieldIndex].info.type != SchemaField::DataType::VECU8 and
					entryMetadata[update.fieldIndex].info.type != SchemaField::DataType::VECU32) {
					throw std::runtime_error("Remove value only works with vectors");
				}
				try {
					removeFieldValue(candidate, update.fieldIndex, update.value);
				} catch (const std::exception& e) {
					std::cerr << "Error Removing value from entry" << update.id << "Field: " << update.fieldIndex
						      << ": " << e.what() << ".\n";
					throw; // Rethrow to allow caller to handle as well
				}
				break;
			}
			default:
				throw std::runtime_error("Unknown update operation.");
		}
		validation::validateUniqueness(database, candidate, entryMetadata, &database[index]);
		database[index] = std::move(candidate);
	}
	return {set.begin(), set.end()};
}
std::vector<Entry> entryDB::getEntries(std::vector<EntryId> ids) {
	if (ids.empty()) {
		return database;
	}

	std::vector<Entry> result;
	for (EntryId id : ids) {
		if (auto it = idMap.find(id); it != idMap.end()) {
			result.push_back(database[it->second]);
		}
		else {
			std::cerr << "Entry ID " << id << " not found in database.\n";
			throw std::runtime_error("Entry ID not found: " + std::to_string(id));
		}
	}
	return result;
}
void entryDB::deleteEntry(const EntryId id, const USER_ACCOUNT_ROLE& role) {
	if (role == USER_ACCOUNT_ROLE::VIEWER) {
		throw std::runtime_error("User does not meet account permission level to delete entries. \n");
		return;
	}

	if (idMap.find(id) != idMap.end()) {
		size_t index = idMap.find(id)->second;
		// Rank Re-Ordering
		if (database[index].rank != 0) {
			for (auto& entry : database) {
				if (entry.rank > database[index].rank) {
					entry.rank--;
				}
			}
		}

		database.erase(database.begin() + index); // may want to use swap and popback or erase_if instead
		constructIdMap(idMap);
	

		std::clog << "Erased entry " << id << " from the database. \n";
	}
}
std::vector<EntryId> entryDB::searchEntryTitles(const std::string& term) {
	std::vector<EntryId> result;
	std::string nTerm = normalizeString(term);
	
	if (nTerm.empty()) {
		return result;
	}

	for (const Entry& entry : database) {
		// Should eventually make this search all string fields in entryMetadata that have a qualifer like "SEARCHABLE"
		if (normalizeString(entry.title).find(nTerm) != std::string::npos) {
			result.push_back(entry.id);
			continue;
		}
		if (normalizeString(entry.alt_title).find(nTerm) != std::string::npos) {
			result.push_back(entry.id);
			continue;
		}
	}

	return result;
}



//====================================
//			Operation Utilities
//====================================
void entryDB::setField(Entry& entry, size_t fieldIndex, const RecordField& value) {
	validation::validateEditPolicy(entryMetadata.at(fieldIndex).info);
	try {
		validateField(entryMetadata[fieldIndex].info, value);
	}
	catch (const std::exception& e) {
		std::cerr << "Error validating input for field \"" << entryMetadata[fieldIndex].info.name
			<< "\" for entry ID " << entry.id << ": " << e.what() << "\n";
		throw; // Rethrow to allow caller to handle as well
	}
	std::visit([&](auto memberPtr, const auto& input) {
		field_ops::setField(entry.*memberPtr, input);
	}, entryMetadata[fieldIndex].ptr, value);
}
void entryDB::addFieldValue(Entry& entry, size_t fieldIndex, const RecordField& value) {
	validation::validateEditPolicy(entryMetadata.at(fieldIndex).info);
	try {
		validateField(entryMetadata[fieldIndex].info, value);
	}
	catch (const std::exception& e) {
		std::cerr << "Error validating input for field \"" << entryMetadata[fieldIndex].info.name
			<< "\" for entry ID " << entry.id << ": " << e.what() << "\n";
		throw; // Rethrow to allow caller to handle as well
	}

	std::visit([&](const auto& memberPtr, const auto& input){
		using FieldType = std::remove_cvref_t<decltype(entry.*memberPtr)>;
		if constexpr (helpers::is_vector_v<FieldType>) {
			vector_ops::addUniqueElement(entry.*memberPtr, input);
		} else {
			throw std::runtime_error("Add requires a vector target.");
		}
	}, entryMetadata[fieldIndex].ptr, value);
}
void entryDB::removeFieldValue(Entry& entry, size_t fieldIndex, const RecordField& value) {
	validation::validateEditPolicy(entryMetadata.at(fieldIndex).info);
	try {
		validateField(entryMetadata[fieldIndex].info, value);
	}
	catch (const std::exception& e) {
		std::cerr << "Error validating input for field \"" << entryMetadata[fieldIndex].info.name
			<< "\" for entry ID " << entry.id << ": " << e.what() << "\n";
		throw; // Rethrow to allow caller to handle as well
	}

	std::visit([&](const auto& memberPtr, const auto& input) {
		using FieldType = std::remove_cvref_t<decltype(entry.*memberPtr)>;

		if constexpr (helpers::is_vector_v<FieldType>) {
			vector_ops::removeElement(entry.*memberPtr, input);
		} else {
			throw std::runtime_error("Remove requires a vector target.");
		}
	}, entryMetadata[fieldIndex].ptr, value);
}
void entryDB::clearField(Entry& entry, size_t fieldIndex) {
	validation::validateEditPolicy(entryMetadata.at(fieldIndex).info);
	if (entryMetadata[fieldIndex].info.presence == FIELD_PRESENCE::REQUIRED) {
		throw std::runtime_error("Cannot clear required field: " + entryMetadata[fieldIndex].info.name);
	}

	std::visit([&](const auto& memberPtr) {
		field_ops::clearField(entry.*memberPtr);
	}, entryMetadata[fieldIndex].ptr);
}
std::string entryDB::normalizeString(const std::string& string) {
	std::string buffer = string;
	std::transform(buffer.begin(), buffer.end(), buffer.begin(), [](unsigned char c) {
		return std::tolower(c);
	});
	return buffer;
}
std::vector<size_t> entryDB::idToIndex(std::vector<EntryId> ids) {
	std::vector<size_t> result;
	for (EntryId id : ids) {
		if (idMap.find(id) != idMap.end()) {
			result.push_back(idMap.find(id)->second);
		}
	}
	return result;
}
void entryDB::addMembership(GroupId group, EntryId entry) {
	membershipMap[group].push_back(entry);
}
void entryDB::setMembership(GroupId group, EntryId entry) {
	database[idMap[entry]].ip_group = group;
	membershipMap[group] = std::vector<EntryId>{entry};
}


//====================================
//			Query Ops
//====================================
std::vector<EntryId> entryDB::getFilteredIDS(const FilterRequest& req) const {
	filterProcessor processor;

	return processor.query(req, *this);
}
// Non Functional
std::vector<EntryId> entryDB::getSortedIDS() {



	return {};
}



//====================================
//			Index Construction
//====================================
void entryDB::constructIdMap(std::unordered_map<EntryId, size_t>& idMap) const {
	idMap.clear();
	for (size_t i = 0; i < database.size(); i++) {
		idMap.emplace(database[i].id, i);
	}
}
void entryDB::constructTableIndexes(IndexStructure& tableIndexes) const {
	tableIndexes.clear();

	for (const EntryField& meta : entryMetadata) { // for every field with a lookup table check if its a real lookup table
		if (meta.info.reference != VALUE_REFERENCE_TYPE::LOOKUP_TABLE) {
			continue;
		}

		const std::string& tableTitle = meta.info.referenceTarget;

		auto table = lookupTables.find(tableTitle);
		if (table == lookupTables.end()) {
			throw std::runtime_error("Missing lookup table: " + tableTitle);
		}

		auto& lookupIndex = tableIndexes[tableTitle];
		lookupIndex.reserve(table->second.size());

		for (LookupId lookupId = 0; lookupId < table->second.size(); lookupId++) {
			lookupIndex.emplace(lookupId, std::vector<EntryId>{});
		}

		for (const Entry& entry : database) { // then for each field with a lookup table check that it fits within the lookup table, if the value is valid add entry id to that lookup table
			std::visit([&](const auto& memberPtr) {
				using FieldType = std::remove_cvref_t<decltype(entry.*memberPtr)>;
				if constexpr (is_vector_v<FieldType>) {
					if constexpr (UnsignedInteger<std::ranges::range_value_t<FieldType>>) {
						for (const auto& element : entry.*memberPtr) {
							if (element >= table->second.size()) {
								throw std::runtime_error(" Element is out of bounds of its fields lookup table. ");
							}
							lookupIndex[static_cast<LookupId>(element)].push_back(entry.id);
						}
					} else {
						throw std::runtime_error(" Expects a only Unsigned Integers in target field vector. ");
					}
				} else if constexpr (UnsignedInteger<FieldType>) {
					if (entry.*memberPtr >= table->second.size()) {
						throw std::runtime_error(" Element is out of bounds of its fields lookup table. ");
					}
					lookupIndex[static_cast<LookupId>(entry.*memberPtr)].push_back(entry.id);
				} else {
					throw std::runtime_error(" Expects a only Unsigned Integers or a vector of  ");
				}
			}, meta.ptr);
		}
	}
}
EntryId entryDB::addId() {
	if (idMap.find(nextId) != idMap.end())
	{
		throw std::runtime_error("Next Id is invalid!");
	}
	EntryId result = nextId;
	nextId++;
	return result;
}
bool entryDB::rankInsert(int rank) {
	if (rank == 0) {
		return false;
	}
	for (size_t i = 0; i < database.size(); i++) {
		if (database[i].rank >= rank) { database[i].rank++; }
	}
	return true;
}



//====================================
//			Validation
//====================================
void entryDB::validateTable(const std::string& title) const {
	for (size_t i = 0; i < entryMetadata.size(); i++) {
		if (entryMetadata[i].info.referenceTarget == title) {
			if (entryMetadata[i].info.reference == VALUE_REFERENCE_TYPE::LOOKUP_TABLE) {
				return;
			} 
			std::cerr << "Field \"" << entryMetadata[i].info.name << "\" does not need a reference table but one is provided. \n";
			return;
		}
	}
	throw std::runtime_error("No field matches the table: " + title);
}
bool entryDB::validateUniqueness() const {
	return validation::validateUniqueness(database, entryMetadata);
}
bool entryDB::validateIds() const {
	return validation::validateIds(database, &Entry::id);
}
bool entryDB::validateRanks() const {
	return validation::validateRanks(database, &Entry::rank);
}
bool entryDB::validateTitles() const {
	return validation::validateTitles(database, &Entry::title);
}
bool entryDB::validateRanges() const {
	for (const auto& field : entryMetadata) {
		if (field.info.reference == VALUE_REFERENCE_TYPE::BOUNDS && field.info.bounds.has_value()) {
			if(std::visit([&](const auto& memberPtr) {
				return !validation::validateRanges(database, memberPtr, field.info.bounds.value());
				}, field.ptr)) {
				return false;
			}
		}
	}
	return true;
}
bool entryDB::validateReferences() const {
	for (const auto& field : entryMetadata) {
		if (field.info.reference == VALUE_REFERENCE_TYPE::LOOKUP_TABLE) {
			if(std::visit([&](const auto& memberPtr) {
				return !validation::validateReferences(database, memberPtr, lookupTables.at(field.info.referenceTarget));
				}, field.ptr)) {
				return false;
			}
		}
	}
	return true;
}
bool entryDB::validateExternal(const groupDB& groups) const {
	return validation::validateExternal(database, &Entry::ip_group, [&groups](GroupId id) { return groups.contains(id); });
}



//====================================
//			Utility
//====================================
RecordField entryDB::getField(EntryId id, size_t fieldIndex) const {
	const auto& index = idMap.find(id);
	if (index == idMap.end()) {
		throw std::runtime_error(" Invalid entry id"); // replace with expected
	} else
		return getFromEntry(database[index->second],fieldIndex);
}
RecordField entryDB::getField(EntryId id, std::string_view fieldName) const {
	const auto& index = idMap.find(id);
	if (index == idMap.end()) {
		throw std::runtime_error(" Invalid entry id"); // replace with expected
	} else {
		auto fieldIndex = fieldNames.at(std::string(fieldName));
		return getFromEntry(database[index->second], fieldIndex);
	}
}
RecordField entryDB::getFromEntry(const Entry& entry, const size_t fieldIndex) const {
	return std::visit([&](auto memberPtr) {
		return RecordField{entry.*memberPtr};
	}, entryMetadata[fieldIndex].ptr);
}
size_t entryDB::getTableSize(const std::string& title) {
	return lookupTables.at(title).size();
}


} // namespace anime::storage
