#include "database_view_test.hpp"
#include "databases/database.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iostream>
#include <limits>
#include <ranges>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <variant>

namespace anime::tests::database::view {
	namespace {
		using namespace anime::storage;
		using namespace anime::storage::columnar;
		using anime::domain::Entry;
		using anime::domain::EntryId;
		using anime::domain::entryMetadata;
		using Metadata = std::remove_cv_t<decltype(entryMetadata)>;
		template <typename Tag>
		struct ExternalDatabase {
			std::unordered_set<std::uint64_t> ids;
			bool contains(std::uint64_t id) const {
				return ids.contains(id);
			}
		};
		struct GroupTargetTag {};
		struct GenreTargetTag {};
		using GroupTarget = ExternalDatabase<GroupTargetTag>;
		using GenreTarget = ExternalDatabase<GenreTargetTag>;
		using ExternalReference = std::variant<std::reference_wrapper<const GroupTarget>, std::reference_wrapper<const GenreTarget>>;
		using Externals = std::unordered_map<std::string, ExternalReference>;
		using View = DatabaseView<EntryId, Entry, Metadata, Externals>;

		void step(std::string_view operation) {
			// Flush before production calls so crashes and iterator aborts retain the operation.
			std::cerr << "  step: " << operation << std::endl;
		}

		template <typename T>
		std::string formatValue(const T& value) {
			std::ostringstream output;
			if constexpr (std::is_same_v<T, std::monostate>) {
				output << "null";
			} else if constexpr (std::is_same_v<T, std::string>) {
				output << '"' << value << '"';
			} else if constexpr (std::ranges::range<T>) {
				output << '[';
				bool first = true;
				for (const auto& element : value) {
					if (!first)
						output << ", ";
					output << formatValue(element);
					first = false;
				}
				output << ']';
			} else if constexpr (std::is_same_v<T, RecordField>) {
				std::visit([&](const auto& field) { output << formatValue(field); }, value);
			} else {
				output << +value;
			}
			return output.str();
		}

		template <typename A, typename B>
		void expect(const A& actual, const B& expected, std::string_view subject) {
			if (actual != expected) {
				throw std::runtime_error(std::string(subject) + "\n  expected: " + formatValue(expected) +
				                         "\n  actual:   " + formatValue(actual));
			}
		}

		template <typename F>
		void expectRejected(F&& operation) {
			try {
				operation();
			} catch (const std::exception& error) {
				std::cerr << "  rejected: " << error.what() << std::endl;
				return;
			}
			throw std::runtime_error("Request rejection\n  expected: std::exception\n  actual:   returned normally");
		}

		Entry row(EntryId id, std::string title, std::vector<std::uint8_t> genres, std::uint8_t fanService) {
			Entry result;
			result.id = id;
			result.title = std::move(title);
			result.genres = std::move(genres);
			result.fan_service = fanService;
			return result;
		}

		RecordData fields(const Entry& entry) {
			RecordData result;
			for (const auto& field : entryMetadata) {
				std::visit([&](auto pointer) { result.emplace_back(entry.*pointer); }, field.ptr);
			}
			return result;
		}

		SchemaData schemaFields() {
			SchemaData result;
			for (const auto& field : entryMetadata) {
				result.push_back({field.info.name, field.info.type, field.info.mode});
			}
			return result;
		}

		struct Fixture {
			DatabaseState<EntryId, Entry> state;
			Metadata metadata = entryMetadata;
			View view{state, metadata};
			const Entry first = row(7, "Silver Moon", {2, 5}, 3);
			const Entry second = row(19, "Golden Sun", {5}, 6);

			explicit Fixture(bool populated = true, bool nullableFanService = false) {
				metadata[10].info.nullability = nullableFanService;
				state.nextId = 41;
				for (const auto& field : metadata) {
					state.columns.push_back(construct(field.info));
				}
				if (populated) {
					seed(first);
					seed(second);
				}
			}

			void seed(const Entry& entry) {
				// Independent column fixture: no unfinished DatabaseView mutation is used for setup.
				for (size_t index = 0; index < entryMetadata.size(); ++index) {
					std::visit(
					    [&](auto pointer) {
						    const auto& value = entry.*pointer;
						    using T = std::remove_cvref_t<decltype(value)>;
						    if constexpr (std::is_same_v<T, std::string>) {
							    std::get<Vector<char>>(state.columns[index]).append_row(value);
						    } else if constexpr (anime::storage::helpers::is_vector_v<T>) {
							    std::get<Vector<typename T::value_type>>(state.columns[index]).append_row(value);
						    } else if constexpr (std::is_same_v<T, bool>) {
							    std::get<Bitmap>(state.columns[index]).push_back(value);
						    } else {
							    std::get<Numeric<T>>(state.columns[index]).push_back(value);
						    }
					    },
					    entryMetadata[index].ptr);
				}
				state.idMap.emplace(entry.id, state.rowCount++);
			}
		};

		RecordData storedRecord(const Fixture& fixture, size_t rowIndex) {
			RecordData result;
			for (size_t index = 0; index < entryMetadata.size(); ++index) {
				std::visit([&](auto pointer) {
					using T = std::remove_cvref_t<decltype(fixture.first.*pointer)>;
					if constexpr (std::is_same_v<T, std::string>) {
						const auto values = std::get<Vector<char>>(fixture.state.columns[index]).row_values(rowIndex);
						result.emplace_back(std::string(values.begin(), values.end()));
					} else if constexpr (anime::storage::helpers::is_vector_v<T>) {
						const auto values = std::get<Vector<typename T::value_type>>(fixture.state.columns[index]).row_values(rowIndex);
						result.emplace_back(T(values.begin(), values.end()));
					} else {
						const auto& column = [&]() -> const auto& {
							if constexpr (std::is_same_v<T, bool>)
								return std::get<Bitmap>(fixture.state.columns[index]);
							else
								return std::get<Numeric<T>>(fixture.state.columns[index]);
						}();
						if (column.is_valid(rowIndex))
							result.emplace_back(static_cast<T>(column.data[rowIndex]));
						else
							result.emplace_back(std::monostate{});
					}
				},
				           entryMetadata[index].ptr);
			}
			return result;
		}

		void expectMutation(const Fixture& fixture, const RecordData& first) {
			expect(fixture.state.rowCount, size_t{2}, "Field mutation preserves database row count");
			expect(fixture.state.nextId, EntryId{41}, "Field mutation preserves next ID");
			expect(fixture.state.idMap.size(), size_t{2}, "Field mutation preserves ID map size");
			expect(fixture.state.idMap.at(7), size_t{0}, "First ID still maps to row zero");
			expect(fixture.state.idMap.at(19), size_t{1}, "Second ID still maps to row one");
			for (const auto& column : fixture.state.columns) {
				std::visit([&](const auto& values) {
					if constexpr (requires { values.offsets; })
						expect(values.offsets.size() - 1, size_t{2}, "Vector column row count");
					else
						expect(values.row_count(), size_t{2}, "Scalar column row count");
				},
				           column);
			}
			expect(storedRecord(fixture, 0), first, "Target row values after field mutation");
			expect(storedRecord(fixture, 1), fields(fixture.second), "Other row is unchanged");
		}

		struct TemporaryDirectory {
			std::filesystem::path path;
			TemporaryDirectory() {
				static std::atomic<unsigned> counter{0};
				for (unsigned attempt = 0; attempt < 100; ++attempt) {
					path = std::filesystem::temp_directory_path() /
					       ("anime-database-view-" + std::to_string(GetCurrentProcessId()) + '-' +
					        std::to_string(counter++));
					if (std::filesystem::create_directory(path))
						return;
				}
				throw std::runtime_error("Could not create isolated temporary fixture directory");
			}
			~TemporaryDirectory() {
				std::error_code ignored;
				std::filesystem::remove_all(path, ignored);
			}
		};

		void runCase(std::string_view name) {
			Fixture fixture(true, name == "clear_nullable_id" || name == "set_nullable_id");
			auto& view = fixture.view;
			if (name == "rank_append") {
				Numeric<std::uint32_t> ranks(true);
				ranks.data = {0, 1, 2, 2, 4};
				ranks.validity = std::vector<bool>{true, true, false, true, true};
				step("view.append_rank(column={data:[0,1,2,2,4],validity:[1,1,0,1,1]},value=u8{2})");
				view.append_rank(ranks, std::uint8_t{2});
				expect(ranks.data, std::vector<std::uint32_t>{0, 1, 2, 3, 5, 2}, "Rank shift preserves null data and lower ranks");
				expect(*ranks.validity, std::vector<bool>{true, true, false, true, true, true}, "Rank append preserves existing validity");
				expect(ranks[0].read().has_value(), true, "Zero rank remains present");
				expect(ranks[2].read().has_value(), false, "Null rank remains null");
			} else if (name == "rank_overflow") {
				Numeric<std::uint32_t> ranks;
				ranks.data = {(std::numeric_limits<std::uint32_t>::max)()};
				step("view.append_rank(column={data:[UINT32_MAX]},value=u32{1}); expected overflow rejection");
				expectRejected([&] { view.append_rank(ranks, std::uint32_t{1}); });
				expect(ranks.data.size(), size_t{1}, "Overflow must not append another rank");
				expect(ranks.data[0], (std::numeric_limits<std::uint32_t>::max)(), "Overflow must not wrap maximum rank");
			} else if (name == "rank_input_overflow") {
				Numeric<std::uint32_t> ranks;
				ranks.data = {1, 2};
				const auto input = std::uint64_t{(std::numeric_limits<std::uint32_t>::max)()} + 1;
				step("view.append_rank(column={data:[1,2]},value=u64{4294967296}); expected narrowing rejection");
				expectRejected([&] { view.append_rank(ranks, input); });
				expect(ranks.data, std::vector<std::uint32_t>{1, 2}, "Oversized input rejected before rank mutation");
			} else if (name == "scalar_uniqueness") {
				Scalar<std::uint32_t> values(true);
				values.data = {0, 5, 5};
				values.validity = std::vector<bool>{true, false, true};
				using anime::schema::UNIQUENESS;
				step("valudateUniqueness(column={data:[0,5,5],validity:[1,0,1]},value=5,policy=ALL_VALUES)");
				expect(validation::valudateUniqueness(values, std::uint32_t{5}, UNIQUENESS::ALL_VALUES), false, "Valid duplicate rejected");
				step("valudateUniqueness(same column,value=5,policy=ALL_VALUES,excludedRow=2)");
				expect(validation::valudateUniqueness(values, std::uint32_t{5}, UNIQUENESS::ALL_VALUES, size_t{2}), true, "Null and excluded rows do not conflict");
				step("valudateUniqueness(same column,value=0,policy=NON_ZERO)");
				expect(validation::valudateUniqueness(values, std::uint32_t{0}, UNIQUENESS::NON_ZERO), true, "NON_ZERO allows repeated zero");
				step("valudateUniqueness(same column,value=0,policy=ALL_VALUES)");
				expect(validation::valudateUniqueness(values, std::uint32_t{0}, UNIQUENESS::ALL_VALUES), false, "ALL_VALUES includes present zero");
			} else if (name == "construct") {
				step("DatabaseView(state={rowCount:2,nextId:41,idMap:{7:0,19:1}}, entryMetadata)");
				View bound(fixture.state, entryMetadata);
				expect(fixture.state.rowCount, size_t{2}, "Binding preserves row count");
				expect(fixture.state.nextId, EntryId{41}, "Binding preserves next ID");
				expect(fixture.state.idMap.at(19), size_t{1}, "Binding preserves ID map");
				expect(fixture.state.columns.size(), entryMetadata.size(), "Binding preserves columns");
			} else if (name == "empty") {
				Fixture empty(false);
				step("empty.view.contains(id=7)");
				expect(empty.view.contains(7), false, "Empty database membership");
				step("empty.view.search(term=\"Moon\")");
				expect(empty.view.search("Moon"), std::vector<EntryId>{}, "Empty search");
			} else if (name == "field_lookup") {
				for (size_t index = 0; index < entryMetadata.size(); ++index) {
					const auto& fieldName = entryMetadata[index].info.name;
					step("view.getFieldIndex(fieldName=\"" + fieldName + "\")");
					expect(view.getFieldIndex(fieldName), index, "Metadata field position");
				}
			} else if (name == "field_lookup_unknown") {
				step("view.getFieldIndex(fieldName=\"not_a_field\")");
				expectRejected([&] { (void)view.getFieldIndex("not_a_field"); });
			} else if (name == "schema_export") {
				step("view.getSchema() and view.getSchema(HEADER_DATABASE, index=0)");
				for (const auto& actual : {view.getSchema(), view.getSchema(FileType::HEADER_DATABASE, 0)}) {
					expect(actual.size(), entryMetadata.size(), "Exported field count");
					for (size_t index = 0; index < actual.size(); ++index) {
						expect(actual[index].name, entryMetadata[index].info.name, "Schema name");
						expect(static_cast<int>(actual[index].type), static_cast<int>(entryMetadata[index].info.type),
						       "Schema data type");
						expect(static_cast<int>(actual[index].mode), static_cast<int>(entryMetadata[index].info.mode),
						       "Schema filter mode");
					}
				}
			} else if (name == "section_export") {
				step("view.getSection() and view.getSection(HEADER_DATABASE, index=0)");
				for (const auto& actual : {view.getSection(), view.getSection(FileType::HEADER_DATABASE, 0)}) {
					expect(actual.recordCount, std::uint32_t{2}, "Section record count");
					expect(actual.fieldCount, static_cast<std::uint32_t>(entryMetadata.size()), "Section field count");
					expect(actual.hasSchema, true, "Records section exports schema");
				}
			} else if (name == "header_export") {
				step("view.getHeader(type=HEADER_DATABASE)");
				const auto actual = view.getHeader(FileType::HEADER_DATABASE);
				expect(static_cast<int>(actual.type), static_cast<int>(FileType::HEADER_DATABASE), "File type");
				if (actual.sectionCount == 0)
					throw std::runtime_error("Database records section\n  expected: at least 1\n  actual:   0");
			} else if (name == "contains") {
				step("view.contains(id=19), view.contains(id=1), view.contains(id=999)");
				expect(view.contains(19), true, "Stored ID membership");
				expect(view.contains(1), false, "Position is not an ID");
				expect(view.contains(999), false, "Missing ID membership");
			} else if (name == "get") {
				step("view.get(id=19)");
				expect(fields(view.get(EntryId{19})), fields(fixture.second), "Retrieved row");
			} else if (name == "get_many") {
				const std::array<EntryId, 3> ids{19, 7, 19};
				step("view.get(ids=[19,7,19])");
				const auto actual = view.get(ids);
				expect(actual.size(), ids.size(), "Requested row count including repeated IDs");
				for (size_t index = 0; index < ids.size(); ++index)
					expect(fields(actual[index]), fields(ids[index] == 7 ? fixture.first : fixture.second), "Requested row");
			} else if (name == "get_missing") {
				step("view.get(id=999)");
				expectRejected([&] { (void)view.get(EntryId{999}); });
			} else if (name == "get_id") {
				step("view.getId(index=0), view.getId(index=1)");
				expect(view.getId(0), EntryId{7}, "First position ID");
				expect(view.getId(1), EntryId{19}, "Second position ID");
			} else if (name == "get_field" || name == "get_field_name") {
				step(name == "get_field" ? "view.getField(id=19,index=2)" : "view.getField(id=19,fieldName=\"title\")");
				const auto actual = name == "get_field" ? view.getField(19, size_t{2}) : view.getField(19, "title");
				expect(actual, RecordField{std::string("Golden Sun")}, "Title field by stored ID");
			} else if (name == "record_export") {
				step("view.getRecord(HEADER_DATABASE,schemaIndex=0,recordIndex=1)");
				expect(view.getRecord(FileType::HEADER_DATABASE, 0, 1), fields(fixture.second), "Serialized second row");
			} else if (name == "add" || name == "add_many") {
				const auto added = row(0, "New Star", {8}, 4);
				std::vector<EntryId> ids;
				if (name == "add") {
					step("view.add(row={id:0,title:\"New Star\",genres:[8],fan_service:4,other fields:0/empty})");
					ids.push_back(view.add(added));
				} else {
					const std::array<Entry, 2> rows{added, row(0, "Another Star", {}, 0)};
					step("view.add(rows=[{id:0,title:\"New Star\",genres:[8],fan_service:4},{id:0,title:\"Another Star\",genres:[],fan_service:0}],other fields=0/empty)");
					ids = view.add(rows);
				}
				expect(ids.size(), name == "add" ? size_t{1} : size_t{2}, "Created ID count");
				for (const auto id : ids) {
					if (id < 41 || id >= fixture.state.nextId) {
						throw std::runtime_error("Allocated ID progression\n  expected: 41 <= ID < nextId\n  actual: ID=" +
						                         std::to_string(id) + ", nextId=" + std::to_string(fixture.state.nextId));
					}
				}
				expect(fixture.state.idMap.size(), size_t{2} + ids.size(), "ID map contains exactly all records");
				for (size_t index = 0; index < ids.size(); ++index) {
					expect(fixture.state.idMap.at(ids[index]), size_t{2} + index, "Created ID maps to stored position");
				}
				if (name == "add_many") {
					expect(ids[0] != ids[1], true, "Bulk allocation returns distinct IDs");
					step("view.get(id=" + std::to_string(ids[1]) + ")");
					expect(fields(view.get(ids[1])), fields(row(ids[1], "Another Star", {}, 0)), "Second created record");
				}
				expect(fixture.state.rowCount, size_t{2} + ids.size(), "Stored row count after creation");
				for (auto& column : fixture.state.columns) {
					std::visit([&](auto& values) { expect(values.row_count(), fixture.state.rowCount, "Column length after creation"); }, column);
				}
				step("view.get(id=7), view.get(id=19)");
				expect(fields(view.get(EntryId{7})), fields(fixture.first), "First existing row unchanged");
				expect(fields(view.get(EntryId{19})), fields(fixture.second), "Second existing row unchanged");
				for (const auto id : ids) {
					step("view.contains(id=" + std::to_string(id) + ")");
					expect(view.contains(id), true, "Returned ID identifies stored row");
				}
				step("view.get(id=" + std::to_string(ids.front()) + ")");
				auto expected = added;
				expected.id = ids.front();
				expect(fields(view.get(ids.front())), fields(expected), "Created record values");
			} else if (name == "update") {
				const std::array<anime::protocol::Update, 2> updates{{{7, anime::schema::UPDATE_OPERATION::SET_FIELD, 2, DataType::STR, std::string("Changed Moon")},
				                                                      {19, anime::schema::UPDATE_OPERATION::SET_FIELD, 10, DataType::U8, std::uint8_t{8}}}};
				step("view.update([{id:7,SET_FIELD,fieldIndex:2,type:STR,value:\"Changed Moon\"},{id:19,SET_FIELD,fieldIndex:10,type:U8,value:8}])");
				view.update(updates);
				expect(std::string(std::get<Vector<char>>(fixture.state.columns[2]).row_values(0).begin(),
				                   std::get<Vector<char>>(fixture.state.columns[2]).row_values(0).end()),
				       std::string("Changed Moon"), "Updated title column");
				expect(std::get<Numeric<std::uint8_t>>(fixture.state.columns[10]).data[1], std::uint8_t{8}, "Updated scalar");
			} else if (name == "delete_one" || name == "delete_many") {
				if (name == "delete_one") {
					step("view.deleteRecords(id=7)");
					view.deleteRecords(EntryId{7});
				} else {
					const std::array<EntryId, 2> ids{19, 7};
					step("view.deleteRecords(ids=[19,7])");
					view.deleteRecords(ids);
				}
				expect(fixture.state.rowCount, name == "delete_one" ? size_t{1} : size_t{0}, "Remaining row count");
				expect(fixture.state.idMap.contains(7), false, "Deleted ID removed from map");
				expect(fixture.state.idMap.size(), fixture.state.rowCount, "ID map size after deletion");
				for (auto& column : fixture.state.columns) {
					std::visit([&](auto& values) { expect(values.row_count(), fixture.state.rowCount, "Column length after deletion"); }, column);
				}
				if (name == "delete_many") {
					expect(fixture.state.idMap.empty(), true, "All deleted IDs removed");
				}
				if (name == "delete_one") {
					expect(fixture.state.idMap.at(19), size_t{0}, "Surviving ID follows compacted position");
					step("view.get(id=19)");
					expect(fields(view.get(EntryId{19})), fields(fixture.second), "Surviving row");
				}
			} else if (name == "search") {
				step("view.search(term=\"mOoN\")");
				expect(view.search("mOoN"), std::vector<EntryId>{7}, "Case insensitive title substring");
			} else if (name == "filter") {
				const anime::filtering::FilterRequest filters{{.name = "fan_service", .range = {.min = 4, .max = 8}}};
				step("view.filter([{name:\"fan_service\",includeAll:[],includeAny:[],exclude:[],range:{min:4,max:8}}])");
				expect(view.filter(filters), std::vector<EntryId>{19}, "Inclusive scalar range filter");
			} else if (name.starts_with("set_") || name.starts_with("add_value") || name == "add_string_id" ||
			           name.starts_with("remove_") || name.starts_with("clear_") || name.starts_with("mutator_") ||
			           name.starts_with("update_")) {
				auto expected = fields(fixture.first);
				if (name == "set_id") {
					step("view.setField(id=7,fieldIndex=2,value=string{\"Changed Moon\"})");
					view.setField(EntryId{7}, 2, std::string("Changed Moon"));
					expected[2] = std::string("Changed Moon");
				} else if (name == "set_scalar_id" || name == "set_nullable_id") {
					if (name == "set_nullable_id")
						std::get<Numeric<std::uint8_t>>(fixture.state.columns[10]).set_null(0);
					step("view.setField(id=7,fieldIndex=10,value=u8{0}); nullable destination starts null when applicable");
					view.setField(EntryId{7}, 10, std::uint8_t{0});
					expected[10] = std::uint8_t{0};
					expect(std::get<Numeric<std::uint8_t>>(fixture.state.columns[10]).is_valid(0), true, "Set marks zero as valid");
				} else if (name == "set_vector_id") {
					step("view.setField(id=7,fieldIndex=6,value=vector<u8>{8,9,10})");
					view.setField(EntryId{7}, 6, std::vector<std::uint8_t>{8, 9, 10});
					expected[6] = std::vector<std::uint8_t>{8, 9, 10};
				} else if (name == "add_value_id" || name == "update_add_value") {
					if (name == "add_value_id") {
						step("view.addtoField(id=7,fieldIndex=6,value=u8{8})");
						view.addtoField(EntryId{7}, 6, std::uint8_t{8});
					} else {
						const std::array<anime::protocol::Update, 1> updates{{{7, anime::schema::UPDATE_OPERATION::ADD_VALUE, 6, DataType::U8, std::uint8_t{8}}}};
						step("view.update([{id:7,operation:ADD_VALUE,fieldIndex:6,type:U8,value:8}])");
						view.update(updates);
					}
					expected[6] = std::vector<std::uint8_t>{2, 5, 8};
				} else if (name == "add_values_id") {
					step("view.addtoField(id=7,fieldIndex=6,value=vector<u8>{8,9})");
					view.addtoField(EntryId{7}, 6, std::vector<std::uint8_t>{8, 9});
					expected[6] = std::vector<std::uint8_t>{2, 5, 8, 9};
				} else if (name == "add_string_id") {
					step("view.addtoField(id=7,fieldIndex=3,value=string{\"Alias\"})");
					view.addtoField(EntryId{7}, 3, std::string("Alias"));
					expected[3] = std::string("Alias");
				} else if (name == "remove_value_id" || name == "update_remove_value" || name == "remove_missing_value_id") {
					const auto removed = std::uint8_t(name == "remove_missing_value_id" ? 9 : 2);
					if (name == "update_remove_value") {
						const std::array<anime::protocol::Update, 1> updates{{{7, anime::schema::UPDATE_OPERATION::REMOVE_VALUE, 6, DataType::U8, removed}}};
						step("view.update([{id:7,operation:REMOVE_VALUE,fieldIndex:6,type:U8,value:2}])");
						view.update(updates);
					} else {
						step("view.removeFieldValue(id=7,fieldIndex=6,value=u8{" + std::to_string(removed) + "})");
						view.removeFieldValue(EntryId{7}, 6, removed);
					}
					if (name != "remove_missing_value_id")
						expected[6] = std::vector<std::uint8_t>{5};
				} else if (name == "remove_values_id") {
					step("view.removeFieldValue(id=7,fieldIndex=6,value=vector<u8>{2,5})");
					view.removeFieldValue(EntryId{7}, 6, std::vector<std::uint8_t>{2, 5});
					expected[6] = std::vector<std::uint8_t>{};
				} else if (name == "clear_id" || name == "update_clear") {
					if (name == "clear_id") {
						step("view.clearField(id=7,fieldIndex=6); expected empty vector, same record");
						view.clearField(EntryId{7}, 6);
					} else {
						const std::array<anime::protocol::Update, 1> updates{{{7, anime::schema::UPDATE_OPERATION::CLEAR_FIELD, 6, DataType::VECU8, std::monostate{}}}};
						step("view.update([{id:7,operation:CLEAR_FIELD,fieldIndex:6,type:VECU8,value:null}])");
						view.update(updates);
					}
					expected[6] = std::vector<std::uint8_t>{};
				} else if (name == "clear_string_id") {
					std::get<Vector<char>>(fixture.state.columns[3]).set_row(0, std::string("Alternate Moon"));
					step("view.clearField(id=7,fieldIndex=3); initial alt_title=\"Alternate Moon\", expected empty string");
					view.clearField(EntryId{7}, 3);
				} else if (name == "clear_scalar_id" || name == "clear_nullable_id") {
					step("view.clearField(id=7,fieldIndex=10); initial fan_service=3, expected " +
					     std::string(name == "clear_nullable_id" ? "null (nullable)" : "u8{0} (nonnullable)"));
					view.clearField(EntryId{7}, 10);
					if (name == "clear_nullable_id")
						expected[10] = std::monostate{};
					else
						expected[10] = std::uint8_t{0};
				} else if (name == "mutator_wrong_type") {
					step("view.setField(id=7,fieldIndex=6,value=string{\"bad\"}); expected type rejection");
					expectRejected([&] { view.setField(EntryId{7}, 6, std::string("bad")); });
				} else if (name == "mutator_scalar_bounds") {
					step("view.setField(id=7,fieldIndex=10,value=u8{11}); bounds=[0,10], expected rejection");
					expectRejected([&] { view.setField(EntryId{7}, 10, std::uint8_t{11}); });
				} else if (name == "mutator_narrowing_rejected") {
					step("view.setField(id=7,fieldIndex=6,value=vector<u16>{256}); destination=vector<u8>, expected rejection");
					expectRejected([&] { view.setField(EntryId{7}, 6, std::vector<std::uint16_t>{256}); });
				} else if (name == "mutator_internal_field") {
					step("view.setField(id=7,fieldIndex=0,value=u32{99}); internal-only ID, expected rejection");
					expectRejected([&] { view.setField(EntryId{7}, 0, std::uint32_t{99}); });
					step("view.clearField(id=7,fieldIndex=0); internal-only ID, expected rejection");
					expectRejected([&] { view.clearField(EntryId{7}, 0); });
				} else if (name == "mutator_missing_id") {
					step("view.setField(id=999,fieldIndex=10,value=u8{4}); expected missing-ID rejection");
					expectRejected([&] { view.setField(EntryId{999}, 10, std::uint8_t{4}); });
				} else if (name == "mutator_bad_field") {
					step("view.setField(id=7,fieldIndex=" + std::to_string(entryMetadata.size()) + ",value=u8{4}); expected field-index rejection");
					expectRejected([&] { view.setField(EntryId{7}, entryMetadata.size(), std::uint8_t{4}); });
				} else if (name == "mutator_scalar_add_rejected") {
					step("view.addtoField(id=7,fieldIndex=10,value=u8{1}); expected unsupported scalar-add rejection");
					expectRejected([&] { view.addtoField(EntryId{7}, 10, std::uint8_t{1}); });
				} else if (name == "mutator_scalar_remove_rejected") {
					step("view.removeFieldValue(id=7,fieldIndex=10,value=u8{3}); expected unsupported scalar-remove rejection");
					expectRejected([&] { view.removeFieldValue(EntryId{7}, 10, std::uint8_t{3}); });
				} else if (name == "update_unknown_operation") {
					const std::array<anime::protocol::Update, 1> updates{{{7, static_cast<anime::schema::UPDATE_OPERATION>(255), 6, DataType::U8, std::uint8_t{2}}}};
					step("view.update([{id:7,operation:255,fieldIndex:6,type:U8,value:2}]); expected rejection");
					expectRejected([&] { view.update(updates); });
				} else {
					throw std::invalid_argument("Unknown mutation scenario: " + std::string(name));
				}
				expectMutation(fixture, expected);
			} else if (name == "schema_record_import" || name == "schema_reordered_import" || name == "schema_invalid_rejected") {
				Fixture imported(false);
				auto schema = schemaFields();
				auto record = fields(fixture.second);
				const SectionHeader section{SectionType::SECTION_DATABASE_RECORDS, "Entry", 1, 15, true};
				step("imported.view.section({SECTION_DATABASE_RECORDS,title:\"Entry\",recordCount:1,fieldCount:15,hasSchema:true})");
				imported.view.section(section);
				if (name == "schema_invalid_rejected") {
					schema[2].type = SchemaField::DataType::U32;
					step("imported.view.schema(section=Entry,schema=entryMetadata except title.type=U32)");
					expectRejected([&] { imported.view.schema(section, schema); });
					expect(imported.state.rowCount, size_t{0}, "Rejected schema preserves empty state");
				} else {
					if (name == "schema_reordered_import") {
						std::ranges::reverse(schema);
						std::ranges::reverse(record);
					}
					step(name == "schema_reordered_import" ? "imported.view.schema(section=Entry,schema=reverse(entryMetadata))" : "imported.view.schema(section=Entry,schema=entryMetadata)");
					imported.view.schema(section, schema);
					step("imported.view.record(section=Entry,record=" + formatValue(record) + ",schema=" + (name == "schema_reordered_import" ? "reverse(entryMetadata)" : "entryMetadata") + ")");
					imported.view.record(section, record, schema);
					expect(imported.state.rowCount, size_t{1}, "Imported row count");
					step("imported.view.get(id=19)");
					expect(fields(imported.view.get(EntryId{19})), fields(fixture.second), "Schema mapped imported row");
				}
			} else if (name == "validate_ids_duplicate" || name == "validate_ranks_duplicate" ||
			           name == "validate_titles_duplicate" || name == "validate_ranges_outside") {
				if (name == "validate_ids_duplicate") {
					std::get<Numeric<EntryId>>(fixture.state.columns[0]).data[1] = 7;
					step("view.validateIds() with stored IDs=[7,7]");
					expect(view.validateIds(), false, "Duplicate IDs rejected");
				} else if (name == "validate_ranks_duplicate") {
					std::get<Numeric<std::uint32_t>>(fixture.state.columns[1]).data = {1, 1};
					step("view.validateRanks() with ranks=[1,1]");
					expect(view.validateRanks(), false, "Duplicate nonzero ranks rejected");
				} else if (name == "validate_titles_duplicate") {
					std::get<Vector<char>>(fixture.state.columns[2]).set_row(1, std::string("Silver Moon"));
					step("view.validateTitles() with titles=[\"Silver Moon\",\"Silver Moon\"]");
					expect(view.validateTitles(), false, "Duplicate nonempty titles rejected");
				} else {
					std::get<Numeric<std::uint8_t>>(fixture.state.columns[10]).data[1] = 11;
					step("view.validateRanges() with fan_service=[3,11], metadata bounds=[0,10]");
					expect(view.validateRanges(), false, "Out of bounds field rejected");
				}
			} else if (name.starts_with("validate_external")) {
				using anime::schema::VALUE_REFERENCE_TYPE;
				GroupTarget groups{{0, 42}};
				GenreTarget genres{{2, 5}};
				Externals external{{"groups", std::cref(groups)}, {"genres", std::cref(genres)}};
				fixture.metadata[14].info.referenceTarget = "groups";
				auto& groupIds = std::get<Numeric<std::uint32_t>>(fixture.state.columns[14]);
				groupIds.data = {0, 42};
				if (name == "validate_external") {
					Fixture empty(false);
					empty.metadata[14].info.referenceTarget = "groups";
					step("empty.view.validateExternal(targets={groups:[0,42],genres:[2,5]})");
					expect(empty.view.validateExternal(external), true, "Empty source with registered target is valid");
					step("view.validateExternal(ip_group=[0,42],groups=[0,42])");
					expect(view.validateExternal(external), true, "Present scalar references, including ID zero, are valid");
				} else if (name == "validate_external_missing_id") {
					groupIds.data[1] = 99;
					step("view.validateExternal(ip_group=[0,99],groups=[0,42])");
					expect(view.validateExternal(external), false, "Missing scalar target ID is rejected");
				} else if (name == "validate_external_missing_target") {
					external.erase("groups");
					step("view.validateExternal(ip_group target=groups,registry={genres:[2,5]}); expected=out_of_range");
					bool rejected = false;
					try {
						(void)view.validateExternal(external);
					} catch (const std::out_of_range& error) {
						rejected = true;
						std::cerr << "  rejected: " << error.what() << std::endl;
					}
					expect(rejected, true, "Missing named target throws out_of_range");
				} else if (name == "validate_external_vector" || name == "validate_external_vector_missing_id") {
					fixture.metadata[6].info.reference = VALUE_REFERENCE_TYPE::FOREIGN_RECORD;
					fixture.metadata[6].info.referenceTarget = "genres";
					step("view.validateExternal(ip_group=[0,42],genres=[[2,5],[5]],targets={groups:[0,42],genres:[2,5]})");
					expect(view.validateExternal(external), true, "Scalar and vector fields resolve distinct target variants");
					if (name == "validate_external_vector_missing_id") {
						genres.ids.erase(5);
						step("view.validateExternal(genres=[[2,5],[5]],genre target IDs=[2])");
						expect(view.validateExternal(external), false, "Missing vector target ID is rejected");
					}
				} else {
					throw std::invalid_argument("Unknown external validation scenario: " + std::string(name));
				}
			} else if (name.starts_with("validate_")) {
				Fixture empty(false);
				step("empty.view." + std::string(name == "validate_ids" ? "validateIds()" : name == "validate_ranks" ? "validateRanks()"
				                                                                        : name == "validate_titles"  ? "validateTitles()"
				                                                                        : name == "validate_ranges"  ? "validateRanges()"
				                                                                                                    : "validateReferences()"));
				bool actual;
				if (name == "validate_ids")
					actual = empty.view.validateIds();
				else if (name == "validate_ranks")
					actual = empty.view.validateRanks();
				else if (name == "validate_titles")
					actual = empty.view.validateTitles();
				else if (name == "validate_ranges")
					actual = empty.view.validateRanges();
				else if (name == "validate_references")
					actual = empty.view.validateReferences();
				else
					throw std::invalid_argument("Unknown validation scenario: " + std::string(name));
				expect(actual, true, "Empty database has no invalid records");
				if (name == "validate_ids" || name == "validate_ranks" || name == "validate_titles" || name == "validate_ranges") {
					step("view validation of valid populated fixture: ids=[7,19],ranks=[0,0],titles=[\"Silver Moon\",\"Golden Sun\"],fan_service=[3,6]");
					if (name == "validate_ids")
						actual = view.validateIds();
					else if (name == "validate_ranks")
						actual = view.validateRanks();
					else if (name == "validate_titles")
						actual = view.validateTitles();
					else
						actual = view.validateRanges();
					expect(actual, true, "Valid populated database passes validation");
				}
			} else if (name == "save_reload" || name == "load_missing" || name == "save_failure") {
				TemporaryDirectory directory;
				if (name == "save_reload") {
					const auto path = directory.path / "records.dat";
					step("view.save(file=\"" + path.string() + "\")");
					view.save(path);
					Fixture restored(false);
					step("restored.view.load(file=\"" + path.string() + "\")");
					restored.view.load(path);
					expect(restored.state.rowCount, size_t{2}, "Reloaded row count");
					step("restored.view.get(id=19)");
					expect(fields(restored.view.get(EntryId{19})), fields(fixture.second), "Reloaded record values");
				} else if (name == "load_missing") {
					const auto path = directory.path / "missing.dat";
					step("view.load(file=\"" + path.string() + "\")");
					expectRejected([&] { view.load(path); });
					expect(fixture.state.rowCount, size_t{2}, "Failed open preserves records");
				} else {
					const auto path = directory.path / "missing-parent" / "records.dat";
					step("view.save(file=\"" + path.string() + "\")");
					expectRejected([&] { view.save(path); });
					expect(fixture.state.rowCount, size_t{2}, "Failed save preserves records");
				}
			} else {
				throw std::invalid_argument("Unknown DatabaseView scenario: " + std::string(name));
			}
		}
	} // namespace

	void run(std::string_view fixture, std::string_view scenario) {
		if (fixture != "entry")
			throw std::invalid_argument("Unsupported DatabaseView fixture: " + std::string(fixture));
		runCase(scenario);
	}
} // namespace anime::tests::database::view
