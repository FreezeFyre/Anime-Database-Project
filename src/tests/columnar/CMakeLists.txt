# Column storage checks are isolated from unfinished database/service implementations.
add_executable(columnar_test
	"columnar_test.cpp"
	"columnar_scalar_test.cpp"
	"columnar_test.hpp"
	"${PROJECT_SOURCE_DIR}/src/databases/columnar.hpp"
	"${PROJECT_SOURCE_DIR}/src/databases/columnar.cpp"
	"${PROJECT_SOURCE_DIR}/src/databases/columnar.tpp"
)
target_include_directories(columnar_test PRIVATE "${PROJECT_SOURCE_DIR}/src")
set_target_properties(columnar_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

set(COLUMNAR_VECTOR_SCENARIOS
	construct construct_nullable_rejected empty reserve append_rows append_element append_elements append_penultimate_row
	set_shorter set_equal set_longer set_empty set_empty_row proxy_assignment
	erase_first_row erase_middle_row erase_last_row erase_empty_row
	erase_selected_rows erase_all_selected_rows erase_no_selected_rows
	erase_row_range erase_empty_row_range erase_full_row_range
	erase_element erase_selected_elements erase_duplicate_elements erase_element_range erase_empty_element_range
	remove_repeated_value remove_missing_value remove_values element_limits
	helper_set helper_set_vector helper_clear helper_clear_empty helper_add_value helper_add_values helper_remove_value helper_remove_values helper_reject_type
)
foreach(element_type IN ITEMS u8 u16 u32 u64 char)
	foreach(scenario IN LISTS COLUMNAR_VECTOR_SCENARIOS)
		set(test_name anime.tests.columnar.vector.${element_type}.${scenario})
		add_test(NAME ${test_name} COMMAND columnar_test vector ${element_type} ${scenario})
		set_tests_properties(${test_name} PROPERTIES TIMEOUT 10
			LABELS "columnar;columnar.vector;${element_type};required")
	endforeach()
endforeach()

# All families use one executable; labels support CTest filtering.
set(COLUMNAR_SCALAR_SCENARIOS
	construct empty reserve read index_read index_write iterator_read iterator_write proxy_copy nullability validity set_null push_back append_range append_empty_range limits
	helper_set helper_clear helper_reject_type helper_add_rejected helper_remove_rejected
	erase_first_row erase_middle_row erase_last_row
	erase_selected_rows erase_all_selected_rows erase_no_selected_rows
	erase_row_range erase_empty_row_range erase_full_row_range
)
foreach(column_family IN ITEMS numeric bitset bitmap)
	set(column_types u8 u16 u32 u64)
	set(column_scenarios ${COLUMNAR_SCALAR_SCENARIOS})
	if(column_family STREQUAL "bitset")
		list(APPEND column_types u128 u256)
	elseif(column_family STREQUAL "bitmap")
		set(column_types bool)
	endif()
	foreach(element_type IN LISTS column_types)
		foreach(nullability IN ITEMS required nullable)
			set(mode_scenarios ${column_scenarios})
			if(nullability STREQUAL "nullable")
				list(APPEND mode_scenarios proxy_null_copy)
			else()
				list(APPEND mode_scenarios proxy_null_to_required)
			endif()
			foreach(scenario IN LISTS mode_scenarios)
				set(test_name anime.tests.columnar.${column_family}.${element_type}.${scenario}_${nullability})
				add_test(NAME ${test_name} COMMAND columnar_test ${column_family} ${element_type} ${scenario} ${nullability})
				set_tests_properties(${test_name} PROPERTIES TIMEOUT 10
					LABELS "columnar;columnar.${column_family};${element_type};${nullability}")
			endforeach()
		endforeach()
	endforeach()
endforeach()
