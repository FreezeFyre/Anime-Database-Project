#include "database_view_test.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

#ifdef _MSC_VER
#	include <crtdbg.h>
#endif

int main(int argc, char** argv) {
#ifdef _MSC_VER
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
	if (argc != 4) {
		std::cerr << "Usage: database_tests view entry <scenario>\n";
		return 2;
	}
	const std::string_view family = argv[1], fixture = argv[2], scenario = argv[3];
	const std::string label = std::string(family) + '<' + std::string(fixture) + "> / " + std::string(scenario);
	std::cerr << "[ RUN  ] database::" << label << std::endl;
	try {
		if (family != "view") {
			throw std::invalid_argument("Unknown database test group: " + std::string(family));
		}
		anime::tests::database::view::run(fixture, scenario);
		std::cout << "[ PASS ] database::" << label << '\n';
		return 0;
	} catch (const std::exception& error) {
		std::cerr << "[ FAIL ] database::" << label << "\n  " << error.what() << '\n';
		return 1;
	}
}