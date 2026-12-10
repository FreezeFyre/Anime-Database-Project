#pragma once

#include <unordered_map>
#include <vector>
#include <filesystem>
#include "domain/entry.hpp"
#include "io/fileHandling.hpp"
#include "validation.hpp"
#include "filtering/filterProcessor.hpp"
#include "../protocol/entry_messages.hpp"

namespace anime::storage {

using anime::domain::USER_ACCOUNT_ROLE;
using anime::domain::Entry;
using anime::domain::EntryId;
using anime::domain::GroupId;
using anime::domain::IndexStructure;
using anime::domain::entryMetadata;
using anime::domain::entryFieldNames;
using anime::schema::FieldInfo;
using anime::protocol::EntryUpdate;
using anime::filtering::FilterRequest;
using anime::filtering::filterProcessor;

template <typename T> struct is_vector : std::false_type {};
template <typename T, typename Allocator> struct is_vector<std::vector<T, Allocator>> : std::true_type {};

class groupDB;

class entryDB {
	private:
		std::unordered_map<EntryId, size_t> idMap; //Maps ids to their index in the vector allowing for database transforms
		EntryId nextId = 50;

		std::vector<Entry> database;
		std::vector<size_t> fieldMap;
		std::unordered_map<std::string, size_t> fieldNames = entryFieldNames;

		std::unordered_map<std::string, std::vector<std::string>> lookupTables;
		std::unordered_map<GroupId, std::vector<EntryId>> membershipMap;

		// Acceleration Structures
		IndexStructure TableIndexes;

	public:
		using IdType = EntryId;

		// File load/save entry points
		void loadEntries(const std::filesystem::path& file);
		void loadLookupTables(const std::filesystem::path& file);
		void saveEntries(const std::filesystem::path& file);

		void resolveMemberships(groupDB& groups); // This should ensure that referenced parent groups exist and then it should attach to its parents

		// File read handlers
		void section(const SectionHeader& header);
		void schema(const SectionHeader& section, const SchemaData& schema);
		void record(const SectionHeader& section, const RecordData& record, const SchemaData& schema);
		void table(const SectionHeader& section, const std::string& table);

		// File write sources
		FileHeader    getHeader      (FileType type);
		SectionHeader getSection     (FileType type, size_t sectionIndex);
		SectionHeader getSection     ();
		SchemaData    getSchema      (FileType type, size_t sectionIndex);
		SchemaData    getSchema      ();
		RecordData    getRecord      (FileType type, size_t sectionIndex, size_t recordIndex);
		RecordData    getTableRecord (FileType type, size_t sectionIndex, size_t rowIndex);
		EntryId       getId          (size_t index) const {
			return static_cast<EntryId>(database[index].id);
		}
		size_t        getFieldIndex  (const std::string& fieldName) const {
			auto it = entryFieldNames.find(fieldName);
			if (it != entryFieldNames.end()) {
				return it->second;
			}
			throw std::runtime_error("Field name not found: " + fieldName);
		}

		// Entry operations
		EntryId              addEntry          (const Entry& entry, const USER_ACCOUNT_ROLE& role);
		std::vector<EntryId> updateEntry       (const std::vector<EntryUpdate>& updates, const USER_ACCOUNT_ROLE& role);
		std::vector<Entry>   getEntries        (std::vector<EntryId> ids);
		void                 deleteEntry       (const EntryId id, const USER_ACCOUNT_ROLE& role);
		std::vector<EntryId> searchEntryTitles (const std::string& term);

		// Operation Utilities
		void setField(Entry& entry, size_t fieldIndex, const RecordField& value);
		void addFieldValue(Entry& entry, size_t fieldIndex, const RecordField& value);
		void removeFieldValue(Entry& entry, size_t fieldIndex, const RecordField& value);
		void clearField(Entry& entry, size_t fieldIndex);
		std::string normalizeString(const std::string& string);
		std::vector<size_t> idToIndex(std::vector<EntryId> ids);
		void addMembership(GroupId group, EntryId entry);
		void setMembership(GroupId group, EntryId entry);

		// Query operations
		std::vector<EntryId> getFilteredIDS(const FilterRequest& filters) const;
		std::vector<EntryId> getSortedIDS();
		inline bool contains(EntryId id) const {
			return idMap.contains(id);
		}

		// Index construction
		void constructIdMap(std::unordered_map<EntryId, size_t>& idMap) const;
		void constructTableIndexes(IndexStructure& tableIndexes) const;
		EntryId addId();
		bool rankInsert(int rank);

		// Validation
		void validateTable(const std::string& title) const;
		bool validateUniqueness() const;
		bool validateIds() const;
		bool validateRanks() const;
		bool validateTitles() const;
		bool validateRanges() const;
		bool validateReferences() const;
		bool validateExternal(const groupDB& groups) const;

		// Utility accessors
		const FieldInfo& getFieldInfo(size_t fieldIndex) const {
			return entryMetadata[fieldIndex].info;
		}
		size_t getSize() const { return database.size(); }
		RecordField getField(EntryId id, size_t fieldIndex) const;
		RecordField getField(EntryId id, std::string_view fieldName) const;
		RecordField getFromEntry(const Entry& entry, const size_t fieldIndex) const;
		size_t getFieldCount() const { return entryMetadata.size(); }
		size_t getTableSize(const std::string& title);


};

} // namespace anime::storage
