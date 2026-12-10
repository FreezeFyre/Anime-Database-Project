#pragma once

#include <iostream>
#include <iomanip>
#include <fstream>
#include <string>
#include <sstream>
#include <vector>
#include <cctype>
#include <algorithm>
#include <limits>
#include <variant>
#include <unordered_map>
#include <unordered_set>
#include <array>
#include <typeinfo>
#include <optional>

#include "io/fileHandling.hpp"
#include "domain/types.hpp"
#include "schema/field.hpp"
#include "filtering/filterProcessor.hpp"
#include "net/protocol/data.hpp"


#include "domain/group.hpp"

namespace anime::storage {
using anime::domain::Group;
using anime::domain::GroupId;
using anime::domain::GroupUpdate;
using anime::domain::EntryId;

using anime::filtering::FilterRequest;
using anime::filtering::filterProcessor;

class entryDB;

class groupDB {
	private:
		std::unordered_map<GroupId, size_t> idMap;
		GroupId nextId = 1;

		std::vector<Group> groups;
		std::vector<size_t> fieldMap;
	public:
		using IdType = GroupId;

		void load(const std::filesystem::path& filename);
		void save(const std::filesystem::path& filename);

		void compile(const entryDB& entries);
		void compile(GroupId id, const entryDB& entries);
		void compile(const std::vector<GroupId>& ids, const entryDB& entries);
		void attachMembers(const std::unordered_map<GroupId, std::vector<EntryId>>& memberships); // this updates/checks that the memberships in groups match declared entry memberships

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
		GroupId getId(size_t index) const;
		size_t getFieldIndex(const std::string& fieldName) const;

		// Mutate Operations
		GroupId addGroup(const Group& group);
		std::vector<GroupId> updateGroups(const std::vector<GroupUpdate>& updates);
		std::vector<Group> getGroups(const std::vector<GroupId>& ids) const;
		// need to add singular get group
		void deleteGroup(const GroupId id);
		std::vector<GroupId> searchGroupTitles(const std::string& term) const;

		// Query Operations
		std::vector<GroupId> getFilteredIds(const FilterRequest& request) const;
		std::vector<GroupId> getSortedIds() const;
		inline bool contains(GroupId id) const {
			return idMap.contains(id);
		}

		// Operation Utilities
		void setField(Group& group, size_t fieldIndex, const RecordField& value);
		void addFieldValue(Group& group, size_t fieldIndex, const RecordField& value);
		void removeFieldValue(Group& group, size_t fieldIndex, const RecordField& value);
		void clearField(Group& group, size_t fieldIndex);


		// Indexing
		// I should have acceleration inexing for groups, names, and ranks
		void constructIdMap(std::unordered_map<GroupId, size_t>& idMap) const;


		// Validation
		std::vector<size_t> validateSchema(const SchemaData& schema) const;

		// Utilities
		RecordField getField(size_t id, size_t fieldIndex) const;
		RecordField getFromGroup(const Group& group, const size_t fieldIndex) const;

};

} // namespace anime::storage
