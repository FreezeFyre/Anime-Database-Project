# One executable hosts DatabaseView now and additional database groups later.
add_executable(database_tests
	"database_tests.cpp"
	"database_view_test.cpp"
	"database_view_test.hpp"
	"${PROJECT_SOURCE_DIR}/src/databases/database.hpp"
	"${PROJECT_SOURCE_DIR}/src/databases/database.tpp"
	"${PROJECT_SOURCE_DIR}/src/databases/columnar.cpp"
	"${PROJECT_SOURCE_DIR}/src/io/fileHandling.cpp"
)
target_include_directories(database_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
set_target_properties(database_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

set(DATABASE_VIEW_SCENARIOS
	construct empty field_lookup field_lookup_unknown schema_export section_export header_export
	contains get get_many get_missing get_id get_field get_field_name record_export
	add add_many update delete_one delete_many search filter
	set_row set_id add_value_row add_value_id remove_value_row remove_value_id clear_row clear_id
	schema_record_import schema_reordered_import schema_invalid_rejected
	validate_ids validate_ranks validate_titles validate_ranges validate_references validate_external
	validate_ids_duplicate validate_ranks_duplicate validate_titles_duplicate validate_ranges_outside
	save_reload load_missing save_failure rank_append rank_overflow rank_input_overflow scalar_uniqueness
)
foreach(scenario IN LISTS DATABASE_VIEW_SCENARIOS)
	set(test_name anime.tests.database.view.entry.${scenario})
	add_test(NAME ${test_name} COMMAND database_tests view entry ${scenario})
	set_tests_properties(${test_name} PROPERTIES TIMEOUT 10 LABELS "database;database.view;entry")
endforeach()
