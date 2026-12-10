#pragma once

#include "io/fileHandling.hpp"

namespace anime::storage {

template <typename Source>
	requires FileWriteSource<Source>
void fileProcessor::saveFile(const std::filesystem::path& file, Source& source, FileType type) {
	namespace fs = std::filesystem;

	fs::path temp = file;
	temp += ".tmp";

	std::ofstream output(temp);
	if (!output.is_open()) {
		throw std::runtime_error("Failed to Open File: " + temp.string());
	}

	FileHeader header = source.getHeader(type);
	header.magic = MAGIC_REFERENCE;
	header.version = FILE_PROCESS_VERSION;

	output << printHeader(header) << "\n";
	output << "\n";

	for (size_t i = 0; i < header.sectionCount; i++) {
		SectionHeader section = source.getSection(type, i);

		output << printSection(section) << "\n";
		output << "\n";

		if (section.hasSchema) {
			SchemaData schema = source.getSchema(type, i);
			output << printSchema(schema) << "\n";
			output << "\n";
		}

		switch (section.type) {
			case SectionType::SECTION_DATABASE_RECORDS:
				for (size_t j = 0; j < section.recordCount; j++) {
					RecordData record = source.getRecord(type, i, j);
					SchemaData schema = source.getSchema(type, i);
					output << printRecord(record, schema) << "\n";
				}
				break;
			case SectionType::SECTION_TAG_LOOKUP:
				for (size_t j = 0; j < section.recordCount; j++) {
					RecordData record = source.getTableRecord(type, i, j);
					if (record.empty() || !std::holds_alternative<std::string>(record[0])) {
						throw std::runtime_error("Table row must contain a string field.");
					}
					output << printTableRow(std::get<std::string>(record[0])) << "\n";
				}
				break;
			default:
				throw std::runtime_error("Unknown Section Type: " + std::to_string(static_cast<int>(section.type)));
		}
	}

	output.flush();
	if (!output) {
		throw std::runtime_error("Failed to write temporary file.");
	}
	output.close();
	if (!output) {
		throw std::runtime_error("Failed to close temporary file.");
	}

	HANDLE hTemp = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (hTemp != INVALID_HANDLE_VALUE) {
		FlushFileBuffers(hTemp);
		CloseHandle(hTemp);
	} else {
		fs::remove(temp);
	}

	if (fs::exists(file)) {
		if (!ReplaceFileW(
			file.c_str(),
			temp.c_str(),
			nullptr,
			REPLACEFILE_IGNORE_ACL_ERRORS,
			nullptr,
			nullptr
		)) {
			DWORD err = GetLastError();
			throw std::runtime_error("ReplaceFileW failed with error code: " + std::to_string(err));
			fs::remove(temp);
		}
	} else {
		if (!MoveFileExW(
			temp.c_str(),
			file.c_str(),
			MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH
			)) {
			DWORD err = GetLastError();
			throw std::runtime_error("MoveFileExW failed with error code:" + std::to_string(err));
			fs::remove(temp);
		}
	}
}

} // namespace anime::storage
