#include "codec.hpp"
#include "entry_messages.hpp"

#include <type_traits>


namespace anime::protocol {

using namespace anime::schema;
using namespace anime::storage;

Update BaseWSC::readUpdate(ByteReader& reader) {
	Update r;

	r.id = reader.read<std::uint32_t>();
	r.operation = static_cast<UPDATE_OPERATION>(reader.read<std::uint8_t>());
	switch (r.operation) {
		case UPDATE_OPERATION::SET_FIELD:
		case UPDATE_OPERATION::CLEAR_FIELD:
		case UPDATE_OPERATION::ADD_VALUE:
		case UPDATE_OPERATION::REMOVE_VALUE:
			break;
		default:
			throw std::runtime_error("Unknown update operation.");
	}
	r.fieldIndex = reader.read<std::uint8_t>();
	r.type = static_cast<DataType>(reader.read<std::uint8_t>());
	switch (r.type) {
		case DataType::BOOL:
			r.value = reader.read<bool>();
			break;
		case DataType::U64:
			r.value = reader.read<std::uint64_t>();
			break;
		case DataType::VECU32:
			r.value = reader.read<std::vector<std::uint32_t>>();
			break;
		case DataType::VECU64:
			r.value = reader.read<std::vector<std::uint64_t>>();
			break;
		case DataType::U8: {
			r.value = reader.read<std::uint8_t>();
			break;
		}
		case DataType::U16: {
			r.value = reader.read<std::uint16_t>();
			break;
		}
		case DataType::U32: {
			r.value = reader.read<std::uint32_t>();
			break;
		}
		case DataType::STR: {
			r.value = reader.read<std::string>();
			break;
		}
		case DataType::VECU8: {
			r.value = reader.read<std::vector<std::uint8_t>>();
			break;
		}
		case DataType::VECU16: {
			r.value = reader.read<std::vector<std::uint16_t>>();
			break;
		}
		default:
			throw std::runtime_error("Unknown update value data type.");
	}
	return r;
}
SchemaData BaseWSC::readSchema(ByteReader& reader) {
	SchemaData result;
	SchemaField buffer;

	size_t fieldCount = reader.read<std::uint32_t>();

	for (size_t i = 0; i < fieldCount; i++) {
		buffer.name = reader.read<std::string>();
		buffer.type = static_cast<SchemaField::DataType>(reader.read<std::uint8_t>());
		buffer.mode = static_cast<SchemaField::FilterMode>(reader.read<std::uint8_t>());
		result.push_back(buffer);
	}

	return result;
}
SectionHeader BaseWSC::readSection(ByteReader& reader) {
	SectionHeader header;

	header.type = static_cast<SectionType>(reader.read<std::uint8_t>());
	header.title = reader.read<std::string>();
	header.recordCount = reader.read<std::uint32_t>();
	header.fieldCount = reader.read<std::uint32_t>();
	header.hasSchema = static_cast<bool>(reader.read<std::uint8_t>());

	return header;
}
void BaseWSC::encodeSection(ByteWriter& encoder, const SectionHeader& section) {
	encoder.write(static_cast<uint8_t>(section.type));
	encoder.write(section.title);
	encoder.write(section.recordCount);
	encoder.write(section.fieldCount);
	encoder.write(static_cast<uint8_t>(section.hasSchema));
}
void BaseWSC::encodeSchema(ByteWriter& encoder, const SchemaData& schema) {
	encoder.write(helpers::checkedConvert<std::uint32_t>(schema.size()));

	for (const auto& field : schema) {
		encoder.write(field.name);
		encoder.write(static_cast<uint8_t>(field.type));
		encoder.write(static_cast<uint8_t>(field.mode));
	}
}

}
