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
using anime::schema::FieldInfo;
using anime::schema::UNIQUENESS;
using anime::schema::EDIT_POLICY;
using anime::storage::DataType;
using anime::storage::SchemaField;
enum class LoginProvider : uint8_t {
	PASSWORD = 0,
	GOOGLE = 1,
	APPLE = 2,
	GITHUB = 3
};
inline LoginProvider login_provider(std::string_view provider) {
	if (provider == "password") {
		return LoginProvider::PASSWORD;
	} else if (provider == "google") {
		return LoginProvider::GOOGLE;
	} else if (provider == "apple") {
		return LoginProvider::APPLE;
	} else if (provider == "github") {
		return LoginProvider::GITHUB;
	}
	throw std::runtime_error("Unknown login provider: " + std::string(provider));
}

struct User {
	UserId id = 0;
	std::string displayName;
	USER_ACCOUNT_ROLE role = USER_ACCOUNT_ROLE::VIEWER;
	bool disabled = false;
};

struct UserIdentity {
	IdentityId id = 0;
	UserId userId = 0;
	LoginProvider provider = LoginProvider::PASSWORD;
	std::string loginKey;
	std::string email;
	std::string providerUserId;
	std::string passwordHash;
	bool disabled = false;
};


using UserMemPtr = std::variant<UserId User::*, std::string User::*, USER_ACCOUNT_ROLE User::*, bool User::*>;

struct UserField {
	FieldInfo info;
	UserMemPtr ptr;
};

inline const std::array<UserField, 4> UserMeta = { {
	{{"id",            SchemaField::DataType::U32, SchemaField::FilterMode::FM_NONE, FIELD_PRESENCE::REQUIRED,       VALUE_REFERENCE_TYPE::NONE, std::nullopt, "", UNIQUENESS::ALL_VALUES, EDIT_POLICY::INTERNAL_ONLY}, &User::id          },
	{{"display_name",  SchemaField::DataType::STR, SchemaField::FilterMode::FM_NONE, FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::NONE, std::nullopt, "", UNIQUENESS::NONE, EDIT_POLICY::EDITABLE}, &User::displayName },
	{{"role",          SchemaField::DataType::U8,  SchemaField::FilterMode::FM_NONE, FIELD_PRESENCE::REQUIRED,       VALUE_REFERENCE_TYPE::NONE, std::nullopt, "", UNIQUENESS::NONE, EDIT_POLICY::INTERNAL_ONLY}, &User::role        },
	{{"disabled",      SchemaField::DataType::BOOL,  SchemaField::FilterMode::FM_NONE, FIELD_PRESENCE::REQUIRED,       VALUE_REFERENCE_TYPE::NONE, std::nullopt, "", UNIQUENESS::NONE, EDIT_POLICY::INTERNAL_ONLY}, &User::disabled    }
} };

inline const std::unordered_map<std::string, size_t> userNameMap = [] {
	std::unordered_map<std::string, size_t> result;
	for (size_t i=0; i<UserMeta.size(); ++i) result.emplace(UserMeta[i].info.name, i);
	return result;
}();

using UserIdentityMemPtr = std::variant<uint32_t UserIdentity::*, LoginProvider UserIdentity::*, std::string UserIdentity::*, bool UserIdentity::*>;
struct IdentityField {
	FieldInfo info;
	UserIdentityMemPtr ptr;
};
inline const std::array<IdentityField, 8> UserIdentityMeta = {
	{{{"id",               SchemaField::DataType::U32, SchemaField::FilterMode::FM_NONE, FIELD_PRESENCE::REQUIRED,       VALUE_REFERENCE_TYPE::NONE, std::nullopt, "", UNIQUENESS::ALL_VALUES, EDIT_POLICY::INTERNAL_ONLY}, &UserIdentity::id             },
	 {{"user_id",          SchemaField::DataType::U32, SchemaField::FilterMode::FM_NONE, FIELD_PRESENCE::REQUIRED,       VALUE_REFERENCE_TYPE::NONE, std::nullopt, "", UNIQUENESS::NONE, EDIT_POLICY::INTERNAL_ONLY}, &UserIdentity::userId         },
	 {{"provider",         SchemaField::DataType::U8,  SchemaField::FilterMode::FM_NONE, FIELD_PRESENCE::REQUIRED,       VALUE_REFERENCE_TYPE::NONE, std::nullopt, "", UNIQUENESS::NONE, EDIT_POLICY::INTERNAL_ONLY}, &UserIdentity::provider       },
	 {{"login_key",        SchemaField::DataType::STR, SchemaField::FilterMode::FM_NONE, FIELD_PRESENCE::REQUIRED,       VALUE_REFERENCE_TYPE::NONE, std::nullopt, "", UNIQUENESS::ALL_VALUES, EDIT_POLICY::INTERNAL_ONLY}, &UserIdentity::loginKey       },
	 {{"email",            SchemaField::DataType::STR, SchemaField::FilterMode::FM_NONE, FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::NONE, std::nullopt, "", UNIQUENESS::NON_ZERO, EDIT_POLICY::INTERNAL_ONLY}, &UserIdentity::email          },
	 {{"provider_user_id", SchemaField::DataType::STR, SchemaField::FilterMode::FM_NONE, FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::NONE, std::nullopt, "", UNIQUENESS::NON_ZERO, EDIT_POLICY::INTERNAL_ONLY}, &UserIdentity::providerUserId },
	 {{"password_hash",    SchemaField::DataType::STR, SchemaField::FilterMode::FM_NONE, FIELD_PRESENCE::FIELD_OPTIONAL, VALUE_REFERENCE_TYPE::NONE, std::nullopt, "", UNIQUENESS::NONE, EDIT_POLICY::INTERNAL_ONLY}, &UserIdentity::passwordHash   },
	 {{"disabled",         SchemaField::DataType::BOOL,  SchemaField::FilterMode::FM_NONE, FIELD_PRESENCE::REQUIRED,       VALUE_REFERENCE_TYPE::NONE, std::nullopt, "", UNIQUENESS::NONE, EDIT_POLICY::INTERNAL_ONLY}, &UserIdentity::disabled       }
	}};
inline const std::unordered_map<std::string, size_t> identityNameMap = [] {
	std::unordered_map<std::string, size_t> result;
	for (size_t i=0; i<UserIdentityMeta.size(); ++i) result.emplace(UserIdentityMeta[i].info.name, i);
	return result;
}();

} // namespace anime::domain

