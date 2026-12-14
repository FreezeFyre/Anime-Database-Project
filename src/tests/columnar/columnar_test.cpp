#include "columnar_test.hpp"
#include "databases/columnar.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#ifdef _MSC_VER
#	include <crtdbg.h>
#endif

namespace anime::tests::columnar::vector {
	namespace {
		using anime::storage::columnar::Vector;

		void require(bool condition, std::string_view message) {
			if (!condition) {
				throw std::runtime_error(std::string(message));
			}
		}

		void step(std::string_view operation) {
			// Flush before entering production code so iterator aborts retain the failing operation.
			std::cerr << "  step: " << operation << std::endl;
		}

		template <typename Range>
		std::string formatValues(const Range& values) {
			std::ostringstream output;
			output << '[';
			bool first = true;
			for (const auto value : values) {
				if (!first) {
					output << ", ";
				}
				// Unary + prints char/uint8_t numerically rather than as control characters.
				output << +value;
				first = false;
			}
			output << ']';
			return output.str();
		}

		template <typename T>
		std::string formatRows(std::initializer_list<std::vector<T>> rows) {
			std::ostringstream output;
			output << '[';
			bool first = true;
			for (const auto& row : rows) {
				if (!first) {
					output << ", ";
				}
				output << formatValues(row);
				first = false;
			}
			output << ']';
			return output.str();
		}

		template <typename T>
		Vector<T> makeColumn(std::initializer_list<std::vector<T>> rows) {
			Vector<T> column;
			for (const auto& row : rows) {
				step("column.append_row(values=" + formatValues(row) + ");");
				column.append_row(row);
			}
			return column;
		}

		// Compare against logical rows, not another implementation of offset mutation.
		template <typename T>
		void expectRows(Vector<T>& column, std::initializer_list<std::vector<T>> rows) {
			std::vector<size_t> expectedOffsets{0};
			std::vector<T> expectedData;
			for (const auto& row : rows) {
				expectedData.insert(expectedData.end(), row.begin(), row.end());
				expectedOffsets.push_back(expectedData.size());
			}

			const auto check = [&](bool condition, const std::string& message) {
				if (!condition) {
					std::ostringstream output;
					output << message << "\n  expected rows: " << formatRows(rows)
					       << "\n  expected offsets: " << formatValues(expectedOffsets)
					       << "\n  actual offsets:   " << formatValues(column.offsets)
					       << "\n  expected data:    " << formatValues(expectedData)
					       << "\n  actual data:      " << formatValues(column.data);
					throw std::runtime_error(output.str());
				}
			};

			check(column.row_count() == rows.size(),
			      "Row count: expected " + std::to_string(rows.size()) + ", got " + std::to_string(column.row_count()));
			check(column.offsets.size() == expectedOffsets.size(),
			      "Offset boundary count: expected " + std::to_string(expectedOffsets.size()) + ", got " +
			          std::to_string(column.offsets.size()));
			check(column.offsets.front() == 0,
			      "First offset: expected 0, got " + std::to_string(column.offsets.front()));
			check(std::ranges::is_sorted(column.offsets), "Offsets must be nondecreasing");
			check(column.offsets.back() == column.data.size(),
			      "Final offset must equal data size: offset is " + std::to_string(column.offsets.back()) +
			          ", data size is " + std::to_string(column.data.size()));

			const auto& readOnly = column;
			size_t rowIndex = 0;
			size_t position = 0;
			for (const auto& expected : rows) {
				const auto rowLabel = "Row " + std::to_string(rowIndex);
				check(column.offsets[rowIndex] == position, rowLabel + " start: expected " + std::to_string(position) +
				                                                ", got " + std::to_string(column.offsets[rowIndex]));
				position += expected.size();
				check(column.offsets[rowIndex + 1] == position, rowLabel + " end: expected " +
				                                                    std::to_string(position) + ", got " +
				                                                    std::to_string(column.offsets[rowIndex + 1]));

				const auto actual = column.row_values(rowIndex);
				check(std::ranges::equal(actual, expected),
				      rowLabel + " values: expected " + formatValues(expected) + ", got " + formatValues(actual));
				const auto indexed = readOnly[rowIndex];
				check(std::ranges::equal(indexed, expected), rowLabel + " const operator[]: expected " +
				                                                 formatValues(expected) + ", got " +
				                                                 formatValues(indexed));
				++rowIndex;
			}
		}

		template <typename T>
		void runCase(std::string_view name) {
			if (name == "construct" || name == "construct_nullable_rejected") {
				using DataType = storage::SchemaField::DataType;
				const auto fieldType = [] {
					if constexpr (std::is_same_v<T, char>)
						return DataType::STR;
					else if constexpr (std::is_same_v<T, std::uint8_t>)
						return DataType::VECU8;
					else if constexpr (std::is_same_v<T, std::uint16_t>)
						return DataType::VECU16;
					else if constexpr (std::is_same_v<T, std::uint32_t>)
						return DataType::VECU32;
					else
						return DataType::VECU64;
				}();
				schema::FieldInfo field{.name = "factory_vector", .type = fieldType};
				require(!field.nullability, "FieldInfo must default to nonnullable storage");
				if (name == "construct_nullable_rejected") {
					field.nullability = true;
					step("construct(nullable vector/string field) must reject unsupported nullability");
					try {
						(void)storage::columnar::construct(field);
					} catch (const std::invalid_argument& error) {
						const std::string message = error.what();
						require(message.find(field.name) != std::string::npos, "Rejection must name the field");
						require(message.find("Nullable") != std::string::npos, "Rejection must explain nullability");
						return;
					}
					throw std::runtime_error("Factory silently accepted unsupported vector/string nullability");
				}
				for (const auto presence : {schema::FIELD_PRESENCE::REQUIRED, schema::FIELD_PRESENCE::FIELD_OPTIONAL}) {
					field.presence = presence;
					step("construct(nonnullable vector/string field)");
					auto constructed = storage::columnar::construct(field);
					require(std::holds_alternative<Vector<T>>(constructed), "Factory returned the wrong column alternative");
					auto& column = std::get<Vector<T>>(constructed);
					expectRows<T>(column, {});
					column.append_row(std::span<const T>{});
					expectRows<T>(column, {{}});
				}
				return;
			}
			if (name == "empty") {
				Vector<T> column;
				expectRows<T>(column, {});
				return;
			}

			step("Construct initial rows [[2, 5, 9], [], [4, 8], [6]]");
			auto column = makeColumn<T>({{2, 5, 9}, {}, {4, 8}, {6}});
			expectRows<T>(column, {{2, 5, 9}, {}, {4, 8}, {6}});

			if (name == "helper_set" || name == "helper_set_vector") {
				const std::vector<T> values{1, 3, 7, 10};
				if (name == "helper_set") {
					step("helpers::setField(column, input=span" + formatValues(values) + ", rowIndex=2); [replace row without changing row count]");
					storage::columnar::helpers::setField(column, std::span<const T>{values}, 2);
				} else if constexpr (std::is_same_v<T, char>) {
					step("helpers::setField(string column, input=string characters" + formatValues(values) + ", rowIndex=2);");
					storage::columnar::helpers::setField(column, std::string(values.begin(), values.end()), 2);
				} else {
					step("helpers::setField(column, input=vector" + formatValues(values) + ", rowIndex=2); [RecordField vector input shape]");
					storage::columnar::helpers::setField(column, values, 2);
				}
				expectRows<T>(column, {{2, 5, 9}, {}, {1, 3, 7, 10}, {6}});
			} else if (name == "helper_clear" || name == "helper_clear_empty") {
				const size_t index = name == "helper_clear" ? 0 : 1;
				step("helpers::clearField(column, rowIndex=" + std::to_string(index) + "); [empty the value, preserve the row]");
				storage::columnar::helpers::clearField(column, index);
				if (name == "helper_clear") {
					expectRows<T>(column, {{}, {}, {4, 8}, {6}});
					step("helpers::clearField(column, rowIndex=0); [clearing twice is idempotent]");
					storage::columnar::helpers::clearField(column, 0);
					expectRows<T>(column, {{}, {}, {4, 8}, {6}});
				} else {
					expectRows<T>(column, {{2, 5, 9}, {}, {4, 8}, {6}});
				}
			} else if (name == "helper_add_value") {
				step("helpers::addToField(column, input=5, rowIndex=0); [append keeps duplicate values]");
				storage::columnar::helpers::addToField(column, T{5}, 0);
				expectRows<T>(column, {{2, 5, 9, 5}, {}, {4, 8}, {6}});
			} else if (name == "helper_add_values") {
				const std::vector<T> values{5, 10};
				if constexpr (std::is_same_v<T, char>) {
					step("helpers::addToField(string column, input=string characters" + formatValues(values) + ", rowIndex=0);");
					storage::columnar::helpers::addToField(column, std::string(values.begin(), values.end()), 0);
				} else {
					step("helpers::addToField(column, input=vector" + formatValues(values) + ", rowIndex=0); [RecordField vector input shape]");
					storage::columnar::helpers::addToField(column, values, 0);
				}
				expectRows<T>(column, {{2, 5, 9, 5, 10}, {}, {4, 8}, {6}});
			} else if (name == "helper_remove_value" || name == "helper_remove_values") {
				step("column = makeColumn<T>({{2,5,2,9,5},{4,8}}); [repeated values distinguish remove from positional erase]");
				column = makeColumn<T>({{2, 5, 2, 9, 5}, {4, 8}});
				if (name == "helper_remove_value") {
					step("helpers::removeFieldValue(column, input=2, rowIndex=0); [remove all matching values]");
					storage::columnar::helpers::removeFieldValue(column, T{2}, 0);
					expectRows<T>(column, {{5, 9, 5}, {4, 8}});
					step("helpers::removeFieldValue(column, input=7, rowIndex=0); [missing value leaves rows unchanged]");
					storage::columnar::helpers::removeFieldValue(column, T{7}, 0);
					expectRows<T>(column, {{5, 9, 5}, {4, 8}});
				} else {
					const std::vector<T> values{2, 5};
					if constexpr (std::is_same_v<T, char>) {
						step("helpers::removeFieldValue(string column, input=string characters" + formatValues(values) + ", rowIndex=0); [remove listed characters, not substrings]");
						storage::columnar::helpers::removeFieldValue(column, std::string(values.begin(), values.end()), 0);
					} else {
						step("helpers::removeFieldValue(column, input=vector" + formatValues(values) + ", rowIndex=0); [RecordField vector input shape]");
						storage::columnar::helpers::removeFieldValue(column, values, 0);
					}
					expectRows<T>(column, {{9}, {4, 8}});
				}
			} else if (name == "helper_reject_type") {
				bool rejected = false;
				step("helpers::setField(vector column, input=bool{true}, rowIndex=0); expected rejection without mutation");
				try {
					storage::columnar::helpers::setField(column, true, 0);
				} catch (const std::exception& error) {
					step("Rejected: " + std::string(error.what()));
					rejected = true;
				}
				require(rejected, "Boolean scalar input must not replace a vector row");
				expectRows<T>(column, {{2, 5, 9}, {}, {4, 8}, {6}});
			} else if (name == "reserve") {
				step("column.reserve_rows(20);");
				column.reserve_rows(20);
				step("column.reserve_elements(50);");
				column.reserve_elements(50);
				require(column.offsets.capacity() >= 21,
				        "Offset capacity: expected at least 21, got " + std::to_string(column.offsets.capacity()));
				require(column.data.capacity() >= 50,
				        "Element capacity: expected at least 50, got " + std::to_string(column.data.capacity()));
				expectRows<T>(column, {{2, 5, 9}, {}, {4, 8}, {6}});
			} else if (name == "append_rows") {
				const std::array<T, 2> values{10, 11};
				step("column.append_row(values=" + formatValues(values) + ");");
				column.append_row(values);
				step("column.append_row(std::span<const T>{});");
				column.append_row(std::span<const T>{});
				expectRows<T>(column, {{2, 5, 9}, {}, {4, 8}, {6}, {10, 11}, {}});
			} else if (name == "append_element") {
				step("column.append_element(0, T{3});");
				column.append_element(0, T{3});
				step("column.append_element(1, T{1});");
				column.append_element(1, T{1});
				step("column.append_element(3, T{7});");
				column.append_element(3, T{7});
				expectRows<T>(column, {{2, 5, 9, 3}, {1}, {4, 8}, {6, 7}});
			} else if (name == "append_penultimate_row") {
				step("column = makeColumn<T>({{2, 5}, {9}});");
				column = makeColumn<T>({{2, 5}, {9}});
				step("column.append_element(rowIndex=0, value=8);");
				column.append_element(0, T{8});
				expectRows<T>(column, {{2, 5, 8}, {9}});
			} else if (name == "append_elements") {
				const std::array<T, 2> values{10, 11};
				step("column.append_elements(2, values=" + formatValues(values) + ");");
				column.append_elements(2, values);
				step("column.append_elements(1, values=" + formatValues(values) + ");");
				column.append_elements(1, values);
				step("column.append_elements(3, std::span<const T>{});");
				column.append_elements(3, std::span<const T>{});
				expectRows<T>(column, {{2, 5, 9}, {10, 11}, {4, 8, 10, 11}, {6}});
			} else if (name == "set_shorter") {
				const std::array<T, 1> values{1};
				step("column.set_row(0, values=" + formatValues(values) + ");");
				column.set_row(0, values);
				expectRows<T>(column, {{1}, {}, {4, 8}, {6}});
			} else if (name == "set_equal") {
				const std::array<T, 3> values{1, 3, 7};
				step("column.set_row(0, values=" + formatValues(values) + ");");
				column.set_row(0, values);
				expectRows<T>(column, {{1, 3, 7}, {}, {4, 8}, {6}});
			} else if (name == "set_longer") {
				const std::array<T, 4> values{1, 3, 7, 10};
				step("column.set_row(2, values=" + formatValues(values) + ");");
				column.set_row(2, values);
				expectRows<T>(column, {{2, 5, 9}, {}, {1, 3, 7, 10}, {6}});
			} else if (name == "set_empty") {
				step("column.set_row(0, std::span<const T>{});");
				column.set_row(0, std::span<const T>{});
				expectRows<T>(column, {{}, {}, {4, 8}, {6}});
			} else if (name == "set_empty_row") {
				const std::array<T, 2> values{1, 3};
				step("column.set_row(1, values=" + formatValues(values) + ");");
				column.set_row(1, values);
				expectRows<T>(column, {{2, 5, 9}, {1, 3}, {4, 8}, {6}});
			} else if (name == "proxy_assignment") {
				const std::array<T, 2> values{1, 3};
				step("column[2] = values=" + formatValues(values) + ";");
				column[2] = std::span<const T>{values};
				expectRows<T>(column, {{2, 5, 9}, {}, {1, 3}, {6}});
			} else if (name == "erase_first_row") {
				step("column.erase_row(0);");
				column.erase_row(0);
				expectRows<T>(column, {{}, {4, 8}, {6}});
			} else if (name == "erase_middle_row") {
				step("column.erase_row(2);");
				column.erase_row(2);
				expectRows<T>(column, {{2, 5, 9}, {}, {6}});
			} else if (name == "erase_last_row") {
				step("column.erase_row(3);");
				column.erase_row(3);
				expectRows<T>(column, {{2, 5, 9}, {}, {4, 8}});
			} else if (name == "erase_empty_row") {
				step("column.erase_row(1);");
				column.erase_row(1);
				expectRows<T>(column, {{2, 5, 9}, {4, 8}, {6}});
			} else if (name == "erase_selected_rows") {
				const std::array<size_t, 3> rows{2, 0, 2};
				step("column.erase_rows(rows=" + formatValues(rows) + ");");
				column.erase_rows(rows);
				expectRows<T>(column, {{}, {6}});
			} else if (name == "erase_all_selected_rows") {
				const std::array<size_t, 4> rows{3, 1, 0, 2};
				step("column.erase_rows(rows=" + formatValues(rows) + ");");
				column.erase_rows(rows);
				expectRows<T>(column, {});
			} else if (name == "erase_no_selected_rows") {
				step("column.erase_rows(std::span<const size_t>{});");
				column.erase_rows(std::span<const size_t>{});
				expectRows<T>(column, {{2, 5, 9}, {}, {4, 8}, {6}});
			} else if (name == "erase_row_range") {
				// All interval APIs use half-open [first, last) ranges.
				step("column.erase_rows(1, 3);");
				column.erase_rows(1, 3);
				expectRows<T>(column, {{2, 5, 9}, {6}});
			} else if (name == "erase_empty_row_range") {
				step("column.erase_rows(1, 1);");
				column.erase_rows(1, 1);
				expectRows<T>(column, {{2, 5, 9}, {}, {4, 8}, {6}});
			} else if (name == "erase_full_row_range") {
				step("column.erase_rows(0, 4);");
				column.erase_rows(0, 4);
				expectRows<T>(column, {});
			} else if (name == "erase_element") {
				step("column.erase_element(0, 1);");
				column.erase_element(0, 1);
				step("column.erase_element(3, 0);");
				column.erase_element(3, 0);
				expectRows<T>(column, {{2, 9}, {}, {4, 8}, {}});
			} else if (name == "erase_selected_elements") {
				step("column = makeColumn<T>({{1, 2, 3, 4, 5}, {9}});");
				column = makeColumn<T>({{1, 2, 3, 4, 5}, {9}});
				const std::array<size_t, 2> elements{1, 3};
				step("column.erase_elements(0, elements=" + formatValues(elements) + "); [row-relative indices]");
				column.erase_elements(0, elements);
				expectRows<T>(column, {{1, 3, 5}, {9}});
			} else if (name == "erase_duplicate_elements") {
				column = makeColumn<T>({{1, 2}, {9}});
				const std::array<size_t, 3> elements{0, 0, 1};
				step("column.erase_elements(rowIndex=0, elements=[0, 0, 1]); [duplicate original indices]");
				column.erase_elements(0, elements);
				expectRows<T>(column, {{}, {9}});
			} else if (name == "erase_element_range") {
				step("column.erase_elements(0, 1, 3);");
				column.erase_elements(0, 1, 3);
				expectRows<T>(column, {{2}, {}, {4, 8}, {6}});
			} else if (name == "erase_empty_element_range") {
				step("column.erase_elements(0, 1, 1);");
				column.erase_elements(0, 1, 1);
				expectRows<T>(column, {{2, 5, 9}, {}, {4, 8}, {6}});
			} else if (name == "remove_repeated_value") {
				step("column = makeColumn<T>({{2, 5, 5, 9, 5, 8}, {5, 7}});");
				column = makeColumn<T>({{2, 5, 5, 9, 5, 8}, {5, 7}});
				step("column.remove_value(0, T{5});");
				column.remove_value(0, T{5});
				expectRows<T>(column, {{2, 9, 8}, {5, 7}});
			} else if (name == "remove_missing_value") {
				step("column.remove_value(0, T{7});");
				column.remove_value(0, T{7});
				expectRows<T>(column, {{2, 5, 9}, {}, {4, 8}, {6}});
			} else if (name == "remove_values") {
				step("column = makeColumn<T>({{2, 5, 5, 9, 5, 8}, {5, 7}});");
				column = makeColumn<T>({{2, 5, 5, 9, 5, 8}, {5, 7}});
				const std::array<T, 2> values{5, 9};
				step("column.remove_values(0, values=" + formatValues(values) + ");");
				column.remove_values(0, values);
				expectRows<T>(column, {{2, 8}, {5, 7}});
			} else if (name == "element_limits") {
				const T maximum = (std::numeric_limits<T>::max)();
				step("column = makeColumn<T>(rows=" + formatRows<T>({{T{}, maximum}, {}}) + ");");
				column = makeColumn<T>({{T{}, maximum}, {}});
				expectRows<T>(column, {{T{}, maximum}, {}});
				if constexpr (sizeof(T) > 1) {
					const T wide = static_cast<T>(std::uint64_t{1} << (sizeof(T) * 8 - 1));
					const std::array<T, 1> values{wide};
					step("column.append_row(values=" + formatValues(values) + ");");
					column.append_row(values);
					expectRows<T>(column, {{T{}, maximum}, {}, {wide}});
				}
			} else {
				throw std::runtime_error("Unknown test scenario: '" + std::string(name) + "'");
			}
		}
	} // namespace

	void run(std::string_view type, std::string_view scenario) {
		if (type == "u8") {
			runCase<std::uint8_t>(scenario);
		} else if (type == "u16") {
			runCase<std::uint16_t>(scenario);
		} else if (type == "u32") {
			runCase<std::uint32_t>(scenario);
		} else if (type == "u64") {
			runCase<std::uint64_t>(scenario);
		} else if (type == "char") {
			runCase<char>(scenario);
		} else {
			throw std::runtime_error("Unsupported Vector element type: '" + std::string(type) +
			                         "' (expected u8, u16, u32, u64, or char)");
		}
	}
} // namespace anime::tests::columnar::vector

int main(int argc, char** argv) {
#ifdef _MSC_VER
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
	if (argc != 4 && argc != 5) {
		std::cerr << "Usage: columnar_test <vector|numeric|bitset|bitmap> <type> <scenario> [required|nullable]\n";
		return 2;
	}
	const std::string_view family = argv[1], type = argv[2], scenario = argv[3];
	const std::string_view mode = argc == 5 ? argv[4] : "required";
	const std::string label =
	    std::string(family) + '<' + std::string(type) + "> / " + std::string(scenario) + " / " + std::string(mode);
	std::cerr << "[ RUN  ] columnar::" << label << std::endl;
	try {
		if (mode != "required" && mode != "nullable")
			throw std::runtime_error("Unknown nullability mode: " + std::string(mode));
		const bool nullable = mode == "nullable";
		if (family == "vector") {
			if (nullable)
				throw std::runtime_error("Vector does not currently expose a validity bitmap");
			anime::tests::columnar::vector::run(type, scenario);
		} else if (family == "numeric") {
			anime::tests::columnar::numeric::run(type, scenario, nullable);
		} else if (family == "bitset") {
			anime::tests::columnar::bitset::run(type, scenario, nullable);
		} else if (family == "bitmap") {
			anime::tests::columnar::bitmap::run(type, scenario, nullable);
		} else {
			throw std::runtime_error("Unknown column family: " + std::string(family));
		}
		std::cout << "[ PASS ] columnar::" << label << '\n';
		return 0;
	} catch (const std::exception& error) {
		std::cerr << "[ FAIL ] columnar::" << label << "\n  " << error.what() << '\n';
		return 1;
	}
}
