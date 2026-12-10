#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>
#include <shared_mutex>
#include <mutex>
#include <chrono>

#include "io/fileHandling.hpp"
#include "protocol/auth_requests.hpp"

#include "domain/user.hpp"

namespace anime::storage {
using anime::domain::UserId;
using anime::domain::IdentityId;
using anime::domain::USER_ACCOUNT_ROLE;
using anime::domain::User;
using anime::domain::UserIdentity;
using anime::domain::LoginProvider;
using anime::protocol::AuthCreateAccountRequest;
using anime::schema::FieldInfo;

class userDB {
	public:
		void load(const std::filesystem::path& filename);
		void save(const std::filesystem::path& filename);

		// File Reading
		void section(const SectionHeader& section);
		void schema(const SectionHeader& section, const SchemaData& schema);
		void record(const SectionHeader& section, const RecordData& record, const SchemaData& schema);
		void table(const SectionHeader& section, const std::string& row);

		// File Writing
		FileHeader getHeader(FileType type) const;
		SectionHeader getSection(FileType type, size_t index) const;
		SchemaData getSchema(FileType type, size_t sectionIndex) const;
		RecordData getRecord(FileType type, size_t sectionIndex, size_t recordIndex) const;
		RecordData getTableRecord(FileType type, size_t sectionIndex, size_t recordIndex) const;


		// Mutate Operations
		void addUser(const User& user);
		void elevateUser(UserId id, USER_ACCOUNT_ROLE newRole, const USER_ACCOUNT_ROLE& role);
		void addIdentity(const UserIdentity& identity);
	    UserId createAccount(const AuthCreateAccountRequest& request, const std::string& argon_password);

		// Query Operations
	    const User& getUser(UserId id) const;
	    const User& getUser(size_t index) const;
	    const UserIdentity& getIdentity(IdentityId id) const;
	    const UserIdentity& getIdentity(size_t index) const;
		IdentityId getIdentityId_LoginKey(const std::string& loginKey) const;

		// Indexing
		void constructUserIdMap(std::unordered_map<UserId, size_t>& userIdMap) const;
		void constructIdentityIdMap(std::unordered_map<IdentityId, size_t>& identityIdMap) const;
	    std::unordered_map<std::string, IdentityId> constructKeyMap(LoginProvider provider);


		// Validation
		bool validatePresence(const RecordField& field, const FieldInfo& info) const;
		std::vector<size_t> validateUserSchema(const SchemaData& schema) const;
		std::vector<size_t> validateIdentitySchema(const SchemaData& schema) const;
	    bool validateUserIds() const;
	    bool validateIdentityIds() const;
	    bool validateEmail(const std::string& email) const;
		void validateIdentity(const UserIdentity& identity) const;

		// Utilities
		RecordField getUserField(size_t id, size_t fieldIndex) const;
		RecordField getIdentityField(size_t id, size_t fieldIndex) const;
		RecordField getFromUser(const User& user, const size_t fieldIndex) const;
		RecordField getFromIdentity(const UserIdentity& identity, const size_t fieldIndex) const;

	private:
	    std::filesystem::path savePath;

		UserId nextUserId = 1;
		IdentityId nextIdentityId = 1;
		std::vector<User> users;
		std::vector<UserIdentity> identities;
		std::unordered_map<UserId, size_t> userIdMap;
		std::unordered_map<IdentityId, size_t> identityIdMap;

		std::unordered_map<std::string, IdentityId> passwordMap;

		std::vector<size_t> userFieldMap;
		std::vector<size_t> identityFieldMap;

};

} // namespace anime::storage
