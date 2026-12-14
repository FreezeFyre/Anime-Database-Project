#include "columnar_test.hpp"
#include "databases/columnar.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace anime::tests::columnar {
	namespace {
		template <typename Column>
		using Value = typename decltype(Column{}.data)::value_type;

		void require(bool condition, const std::string& message) {
			if (!condition)
				throw std::runtime_error(message);
		}
		void step(std::string_view message) {
			std::cerr << "  step: " << message << std::endl;
		}
		template <typename T>
		void printValue(std::ostream& out, const T& value) {
			if constexpr (requires { value.has_value(); *value; }) {
				if (value)
					printValue(out, *value);
				else
					out << "nullopt";
			} else if constexpr (std::is_arithmetic_v<T>)
				out << +value;
			else {
				out << '{';
				for (size_t i = 0; i < value.size(); ++i) {
					if (i)
						out << ", ";
					out << value[i];
				}
				out << '}';
			}
		}
		template <typename T>
		std::string formatValue(const T& value) {
			std::ostringstream output;
			printValue(output, value);
			return output.str();
		}
		template <typename Range>
		std::string format(const Range& values) {
			std::ostringstream out;
			out << '[';
			bool first = true;
			for (const auto value : values) {
				if (!first)
					out << ", ";
				printValue(out, value);
				first = false;
			}
			out << ']';
			return out.str();
		}
		template <typename T>
		T sample(unsigned value) {
			if constexpr (std::is_arithmetic_v<T>)
				return static_cast<T>(value);
			else {
				T result{};
				for (size_t i = 0; i < result.size(); ++i)
					result[i] = std::uint64_t{value} << (i * 13);
				return result;
			}
		}
		template <typename T>
		T maximum() {
			if constexpr (std::is_arithmetic_v<T>)
				return (std::numeric_limits<T>::max)();
			else {
				T result{};
				result.fill((std::numeric_limits<std::uint64_t>::max)());
				return result;
			}
		}
		template <typename Column>
		auto makeFixture(bool nullable) {
			using T = Value<Column>;
			Column column;
			if constexpr (std::is_same_v<T, bool>)
				column.data = {false, true, false, true, true};
			else
				column.data = {sample<T>(2), sample<T>(5), sample<T>(9), sample<T>(4), sample<T>(8)};
			if (nullable)
				column.validity = std::vector<bool>{true, false, true, false, true};
			return column;
		}
		template <typename Column>
		void expect(Column& column, const std::vector<Value<Column>>& expected,
		            const std::optional<std::vector<bool>>& validity) {
			require(std::ranges::equal(column.data, expected),
			        "Stored rows: expected " + format(expected) + ", got " + format(column.data));
			require(column.validity == validity, "Validity: expected " + (validity ? format(*validity) : "absent") +
			                                         ", got " +
			                                         (column.validity ? format(*column.validity) : "absent"));
			step("const column.row_count();");
			const auto actualCount = std::as_const(column).row_count();
			require(actualCount == expected.size(),
			        "Row count: expected " + std::to_string(expected.size()) + ", got " + std::to_string(actualCount));
		}
		template <typename Column>
		void runCase(std::string_view scenario, bool nullable, storage::SchemaField::DataType fieldType) {
			using T = Value<Column>;
			static_assert(std::same_as<decltype(std::declval<const Column&>()[size_t{}]), std::optional<T>>);
			static_assert(std::same_as<decltype(std::declval<const Column&>().row_value(size_t{})), std::optional<T>>);
			static_assert(std::same_as<decltype(std::declval<Column&>()[size_t{}].read()), std::optional<T>>);
			if (scenario == "construct") {
				schema::FieldInfo field{.name = "factory_scalar", .type = fieldType};
				require(!field.nullability, "FieldInfo must default to nonnullable storage");
				auto defaultColumn = storage::columnar::construct(field);
				require(std::holds_alternative<Column>(defaultColumn), "Factory returned the wrong column alternative");
				require(!std::get<Column>(defaultColumn).validity, "Default field must not allocate validity");
				for (const auto presence : {schema::FIELD_PRESENCE::REQUIRED, schema::FIELD_PRESENCE::FIELD_OPTIONAL}) {
					field.presence = presence;
					field.nullability = nullable;
					step("construct(field) with explicit nullability and independent field presence");
					auto constructed = storage::columnar::construct(field);
					require(std::holds_alternative<Column>(constructed), "Factory returned the wrong column alternative");
					auto& column = std::get<Column>(constructed);
					require(column.validity.has_value() == nullable, "Factory must honor explicit nullability");
					require(column.data.empty(), "Factory must construct an empty column");
					require(!column.validity || column.validity->empty(), "New validity bitmap must be empty");
					require(column.is_nullable() == nullable, "Column nullability must match metadata");
					column.push_back(T{});
					require(column.is_valid(0), "A stored zero/false value must remain valid in either mode");
					column.set_null(0);
					require(column.is_valid(0) == !nullable, "Only nullable storage may mark a row null");
				}
				return;
			}
			Column column;
			if (nullable)
				column.validity.emplace();
			if (scenario == "empty") {
				expect<Column>(column, {}, column.validity);
				return;
			}
			column = makeFixture<Column>(nullable);
			step("Fixture: data=" + format(column.data) +
			     ", validity=" + (column.validity ? format(*column.validity) : "absent"));
			std::vector<T> expected(column.data.begin(), column.data.end());
			auto validity = column.validity;
			const auto eraseExpected = [&](const std::vector<size_t>& indices) {
				std::vector<T> kept;
				std::optional<std::vector<bool>> keptValidity;
				if (validity)
					keptValidity.emplace();
				for (size_t i = 0; i < expected.size(); ++i) {
					if (std::ranges::find(indices, i) != indices.end())
						continue;
					kept.push_back(expected[i]);
					if (keptValidity)
						keptValidity->push_back((*validity)[i]);
				}
				expected = std::move(kept);
				validity = std::move(keptValidity);
			};
			if (scenario == "helper_set") {
				step("helpers::setField(column, input=" + formatValue(maximum<T>()) + ", rowIndex=1); [assign into initially null row when nullable]");
				storage::columnar::helpers::setField(column, maximum<T>(), 1);
				expected[1] = maximum<T>();
				if (validity)
					(*validity)[1] = true;
				step("helpers::setField(column, input=" + formatValue(T{}) + ", rowIndex=0); [zero/false remains a present value]");
				storage::columnar::helpers::setField(column, T{}, 0);
				expected[0] = T{};
				if (validity)
					(*validity)[0] = true;
				require(column[0].read() == std::optional<T>{T{}}, "Setting zero/false must produce a valid stored value");
			} else if (scenario == "helper_clear") {
				for (const size_t index : {size_t{0}, size_t{1}}) {
					step("helpers::clearField(column, rowIndex=" + std::to_string(index) + "); expected=" + (nullable ? std::string("nullopt") : formatValue(T{})));
					storage::columnar::helpers::clearField(column, index);
					if (validity) {
						(*validity)[index] = false;
						// Null rows do not prescribe the underlying stored bits.
						expected[index] = T(column.data[index]);
					} else {
						expected[index] = T{};
					}
					const std::optional<T> wanted = nullable ? std::nullopt : std::optional<T>{T{}};
					require(column[index].read() == wanted, "Cleared row: expected " + formatValue(wanted) + ", got " + formatValue(column[index].read()));
				}
			} else if (scenario == "helper_reject_type" || scenario == "helper_add_rejected" || scenario == "helper_remove_rejected") {
				bool rejected = false;
				try {
					if (scenario == "helper_reject_type") {
						step("helpers::setField(scalar column, input=string{wrong type}, rowIndex=0); expected rejection without mutation");
						storage::columnar::helpers::setField(column, std::string("wrong type"), 0);
					} else if (scenario == "helper_add_rejected") {
						step("helpers::addToField(scalar column, input=" + formatValue(sample<T>(1)) + ", rowIndex=0); expected rejection without mutation");
						storage::columnar::helpers::addToField(column, sample<T>(1), 0);
					} else {
						step("helpers::removeFieldValue(scalar column, input=" + formatValue(sample<T>(1)) + ", rowIndex=0); expected rejection without mutation");
						storage::columnar::helpers::removeFieldValue(column, sample<T>(1), 0);
					}
				} catch (const std::exception& error) {
					step("Rejected: " + std::string(error.what()));
					rejected = true;
				}
				require(rejected, "Unsupported scalar helper operation must throw");
			} else if (scenario == "reserve") {
				step("column.reserve_rows(capacity=40);");
				column.reserve_rows(40);
				require(column.data.capacity() >= 40, "Data capacity must be at least 40");
				if (column.validity)
					require(column.validity->capacity() >= 40, "Validity capacity must be at least 40");
			} else if (scenario == "read" || scenario == "index_read") {
				const Column& readOnly = column;
				for (size_t i = 0; i < expected.size(); ++i) {
					const std::optional<T> wanted = validity && !(*validity)[i]
					                                    ? std::nullopt
					                                    : std::optional<T>{T(expected[i])};
					std::optional<T> actual;
					if (scenario == "index_read") {
						step("mutable column[" + std::to_string(i) + "].read(); expected=" + formatValue(wanted));
						actual = column[i].read();
						require(actual == wanted, "Mutable proxy read: expected " + formatValue(wanted) +
						                              ", got " + formatValue(actual));
						require(column[i].has_value() == wanted.has_value(), "Proxy presence disagrees with stored validity");
						step("const column[" + std::to_string(i) + "]; expected=" + formatValue(wanted));
						actual = readOnly[i];
					} else {
						step("const column.row_value(rowIndex=" + std::to_string(i) + "); expected=" + formatValue(wanted));
						actual = readOnly.row_value(i);
					}
					require(actual == wanted, "Row " + std::to_string(i) + ": expected " + formatValue(wanted) +
					                              ", got " + formatValue(actual));
				}
			} else if (scenario == "iterator_read") {
				static_assert(std::ranges::input_range<Column>);
				static_assert(std::ranges::input_range<const Column>);
				Column empty;
				step("empty.begin() == empty.end(); const empty.begin() == const empty.end();");
				require(empty.begin() == empty.end(), "Empty mutable range must have no rows");
				require(std::as_const(empty).begin() == std::as_const(empty).end(), "Empty const range must have no rows");
				size_t visited = 0;
				step("std::views::enumerate(const column); [null rows remain present as nullopt]");
				for (auto&& [index, actual] : std::views::enumerate(std::as_const(column))) {
					require(static_cast<size_t>(index) == visited, "Const enumeration index mismatch");
					require(visited < expected.size(), "Const iteration produced extra rows");
					const std::optional<T> wanted = validity && !(*validity)[visited]
					                                    ? std::nullopt
					                                    : std::optional<T>{T(expected[visited])};
					require(actual == wanted, "Const iterated row " + std::to_string(visited) + ": expected " +
					                              formatValue(wanted) + ", got " + formatValue(actual));
					++visited;
				}
				require(visited == expected.size(), "Const iteration omitted rows");
				visited = 0;
				step("std::views::enumerate(mutable column); proxy.read(); proxy.has_value();");
				for (auto&& [index, proxy] : std::views::enumerate(column)) {
					require(static_cast<size_t>(index) == visited, "Mutable enumeration index mismatch");
					require(visited < expected.size(), "Mutable iteration produced extra rows");
					const std::optional<T> wanted = validity && !(*validity)[visited]
					                                    ? std::nullopt
					                                    : std::optional<T>{T(expected[visited])};
					const auto actual = proxy.read();
					require(actual == wanted, "Mutable iterated row " + std::to_string(visited) + ": expected " +
					                              formatValue(wanted) + ", got " + formatValue(actual));
					require(proxy.has_value() == wanted.has_value(), "Iterated proxy validity mismatch");
					++visited;
				}
				require(visited == expected.size(), "Mutable iteration omitted rows");
			} else if (scenario == "iterator_write") {
				step("for (auto&& proxy : column) proxy = T{}; [write present zero/false into every row]");
				size_t visited = 0;
				for (auto&& proxy : column) {
					proxy = T{};
					require(proxy.has_value(), "Iterator assignment must mark the row valid");
					require(proxy.read() == std::optional<T>{T{}}, "Stored zero/false must be present, not null");
					++visited;
				}
				require(visited == expected.size(), "Mutable assignment iteration omitted rows");
				std::ranges::fill(expected, T{});
				if (validity)
					std::ranges::fill(*validity, true);
			} else if (scenario == "index_write") {
				for (const size_t i : {size_t{1}, size_t{2}}) {
					step("column[" + std::to_string(i) + "] = " + formatValue(maximum<T>()) + ";");
					column[i] = maximum<T>();
					expected[i] = maximum<T>();
					if (validity)
						(*validity)[i] = true;
				}
			} else if (scenario == "proxy_copy") {
				step("column[1] = column[2]; [copy valid row into initially null destination]");
				column[1] = column[2];
				expected[1] = expected[2];
				if (validity)
					(*validity)[1] = true;
				step("column[2] = column[2]; [self assignment]");
				column[2] = column[2];
			} else if (scenario == "proxy_null_copy") {
				require(nullable, "proxy_null_copy requires nullable mode");
				step("column[2] = column[1]; [copy null row]");
				column[2] = column[1];
				(*validity)[2] = false;
				require(!column[2].read().has_value(), "Null proxy read must return nullopt");
			} else if (scenario == "proxy_null_to_required") {
				Column source = makeFixture<Column>(true);
				step("requiredColumn[2] = nullableSource[1]; [null source must throw invalid_argument]");
				bool rejected = false;
				try {
					column[2] = source[1];
				} catch (const std::invalid_argument&) {
					rejected = true;
				}
				require(rejected, "Null proxy assignment to required column must throw invalid_argument");
			} else if (scenario == "nullability") {
				step("const column.is_nullable(); expected=" + std::to_string(nullable));
				require(std::as_const(column).is_nullable() == nullable, "is_nullable must report validity presence");
			} else if (scenario == "validity") {
				for (size_t i = 0; i < expected.size(); ++i) {
					const bool wanted = !validity || (*validity)[i];
					step("const column.is_valid(rowIndex=" + std::to_string(i) + "); expected=" + std::to_string(wanted));
					require(std::as_const(column).is_valid(i) == wanted, "is_valid(" + std::to_string(i) +
					                                                         "): expected " + std::to_string(wanted));
				}
			} else if (scenario == "set_null") {
				step("column.set_null(rowIndex=2);");
				column.set_null(2);
				if (validity)
					(*validity)[2] = false;
				const std::optional<T> wanted = nullable ? std::nullopt : std::optional<T>{T(expected[2])};
				require(column[2].read() == wanted, "set_null read: expected " + formatValue(wanted));
			} else if (scenario == "push_back") {
				step("column.push_back(value=" + formatValue(sample<T>(1)) + ");");
				column.push_back(sample<T>(1));
				expected.push_back(sample<T>(1));
				if (validity)
					validity->push_back(true);
			} else if (scenario == "limits") {
				step("push_back zero and maximum values");
				for (const T value : {T{}, maximum<T>()}) {
					step("column.push_back(value=" + formatValue(value) + ");");
					column.push_back(value);
					expected.push_back(value);
					if (validity)
						validity->push_back(true);
				}
			} else if (scenario == "append_range") {
				const std::array<T, 3> values{maximum<T>(), T{}, sample<T>(1)};
				step("column.append_range(values=" + format(values) + ");");
				column.append_range(std::span<const T>{values});
				expected.insert(expected.end(), values.begin(), values.end());
				if (validity)
					validity->insert(validity->end(), values.size(), true);
			} else if (scenario == "append_empty_range") {
				step("column.append_range(values=[]);");
				column.append_range(std::span<const T>{});
			} else if (scenario == "erase_first_row" || scenario == "erase_middle_row" ||
			           scenario == "erase_last_row") {
				const size_t index = scenario == "erase_first_row" ? 0 : scenario == "erase_middle_row" ? 2
				                                                                                        : 4;
				step("column.erase_row(rowIndex=" + std::to_string(index) + ");");
				column.erase_row(index);
				eraseExpected({index});
			} else if (scenario == "erase_selected_rows") {
				const std::array<size_t, 3> rows{3, 0, 3};
				step("column.erase_rows(rows=" + format(rows) + "); [original row indices]");
				column.erase_rows(std::span<const size_t>{rows});
				eraseExpected({0, 3});
			} else if (scenario == "erase_all_selected_rows") {
				const std::array<size_t, 5> rows{4, 2, 0, 3, 1};
				step("column.erase_rows(rows=" + format(rows) + "); [original row indices]");
				column.erase_rows(std::span<const size_t>{rows});
				eraseExpected({0, 1, 2, 3, 4});
			} else if (scenario == "erase_no_selected_rows") {
				step("column.erase_rows(rows=[]);");
				column.erase_rows(std::span<const size_t>{});
			} else if (scenario == "erase_row_range") {
				step("column.erase_rows(firstRow=1, lastRow=4); [1,4)");
				column.erase_rows(1, 4);
				eraseExpected({1, 2, 3});
			} else if (scenario == "erase_empty_row_range") {
				step("column.erase_rows(firstRow=2, lastRow=2); [2,2)");
				column.erase_rows(2, 2);
			} else if (scenario == "erase_full_row_range") {
				step("column.erase_rows(firstRow=0, lastRow=5); [0,5)");
				column.erase_rows(0, 5);
				eraseExpected({0, 1, 2, 3, 4});
			} else
				throw std::runtime_error("Unknown scalar scenario: " + std::string(scenario));
			expect<Column>(column, expected, validity);
		}
	} // namespace

	namespace numeric {
		void run(std::string_view type, std::string_view scenario, bool nullable) {
			if (type == "u8")
				return runCase<storage::columnar::Numeric<std::uint8_t>>(scenario, nullable, storage::SchemaField::DataType::U8);
			if (type == "u16")
				return runCase<storage::columnar::Numeric<std::uint16_t>>(scenario, nullable, storage::SchemaField::DataType::U16);
			if (type == "u32")
				return runCase<storage::columnar::Numeric<std::uint32_t>>(scenario, nullable, storage::SchemaField::DataType::U32);
			if (type == "u64")
				return runCase<storage::columnar::Numeric<std::uint64_t>>(scenario, nullable, storage::SchemaField::DataType::U64);
			throw std::runtime_error("Unsupported numeric type: " + std::string(type));
		}
	} // namespace numeric

	namespace bitset {
		void run(std::string_view type, std::string_view scenario, bool nullable) {
			if (type == "u8")
				return runCase<storage::columnar::Bitset<std::uint8_t>>(scenario, nullable, storage::SchemaField::DataType::BITMASKU8);
			if (type == "u16")
				return runCase<storage::columnar::Bitset<std::uint16_t>>(scenario, nullable, storage::SchemaField::DataType::BITMASKU16);
			if (type == "u32")
				return runCase<storage::columnar::Bitset<std::uint32_t>>(scenario, nullable, storage::SchemaField::DataType::BITMASKU32);
			if (type == "u64")
				return runCase<storage::columnar::Bitset<std::uint64_t>>(scenario, nullable, storage::SchemaField::DataType::BITMASKU64);
			if (type == "u128")
				return runCase<storage::columnar::Bitset<std::array<std::uint64_t, 2>>>(scenario, nullable, storage::SchemaField::DataType::BITMASKU128);
			if (type == "u256")
				return runCase<storage::columnar::Bitset<std::array<std::uint64_t, 4>>>(scenario, nullable, storage::SchemaField::DataType::BITMASKU256);
			throw std::runtime_error("Unsupported bitset type: " + std::string(type));
		}
	} // namespace bitset

	namespace bitmap {
		void run(std::string_view type, std::string_view scenario, bool nullable) {
			if (type == "bool")
				return runCase<storage::columnar::Bitmap>(scenario, nullable, storage::SchemaField::DataType::BOOL);
			throw std::runtime_error("Unsupported bitmap type: " + std::string(type));
		}
	} // namespace bitmap
} // namespace anime::tests::columnar
