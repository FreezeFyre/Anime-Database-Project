#pragma once
#include <string_view>

namespace anime::tests::columnar {
	namespace vector {
		void run(std::string_view type, std::string_view scenario);
	}
	namespace numeric {
		void run(std::string_view type, std::string_view scenario, bool nullable);
	}
	namespace bitset {
		void run(std::string_view type, std::string_view scenario, bool nullable);
	}
	namespace bitmap {
		void run(std::string_view type, std::string_view scenario, bool nullable);
	}
} // namespace anime::tests::columnar
