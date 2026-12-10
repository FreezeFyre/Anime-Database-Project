# Testing

[CMakeLists.txt](../CMakeLists.txt) registers standalone executables with CTest; the columnar matrix is
in [src/tests/columnar/CMakeLists.txt](../src/tests/columnar/CMakeLists.txt). Prefer a Debug build so
assertions remain enabled. Configure using the [README](../README.md) before running these commands.
The commands document available checks; test registration alone does not establish passing behavior.

## Column storage

One `columnar_test` executable serves all four column families, independently of unfinished service and
database implementations. The matrix covers vector, numeric, bitset, and bitmap columns; use
`ctest --test-dir build -N -L columnar` to list the current cases. It does not register a test named
simply `columnar_test`.

```powershell
cmake --build build --target columnar_test
ctest --test-dir build -N -L columnar
ctest --test-dir build -L columnar --output-on-failure
ctest --test-dir build -L '^columnar\.vector$' --output-on-failure
ctest --test-dir build -R '^anime\.tests\.columnar\.numeric\.u32\.push_back_nullable$' --output-on-failure
```

CTest names follow these patterns:

- `anime.tests.columnar.vector.<type>.<scenario>`
- `anime.tests.columnar.<numeric|bitset|bitmap>.<type>.<scenario>_<required|nullable>`

All cases have label `columnar` and a family label such as `columnar.numeric`, plus an element-type
label. Scalar families also have a `required` or `nullable` label. CTest `-L` matches a regular expression;
anchor family labels when selecting exactly one family. Each registered case has a ten-second timeout.

The executable also accepts a single case directly:

```powershell
.\build\columnar_test.exe vector u8 append_rows
.\build\columnar_test.exe numeric u32 push_back nullable
.\build\columnar_test.exe bitset u128 index_write required
.\build\columnar_test.exe bitmap bool index_write nullable
```

Syntax: `columnar_test <vector|numeric|bitset|bitmap> <type> <scenario> [required|nullable]`.
The default mode is `required`; vector does not support nullable mode. Vector types are `u8`, `u16`,
`u32`, `u64`, and `char`; numeric uses the unsigned integer types; bitset additionally supports `u128`
and `u256`; bitmap uses `bool`. Scenario lists live in the columnar CMake file next to their registrations.
The `construct` scenarios check FieldInfo factory alternatives and explicit nullability independently of field presence.
Numeric, bitset, and bitmap construction supports both modes. Vector/string construction rejects nullable metadata;
the `construct_nullable_rejected` scenario checks that rejection while running in required CLI mode.
The runner and scalar-family checks are in `src/tests/columnar/`. Scalar cases cover mutable and const
indexing, proxy copies, null-to-value assignment, null-to-required rejection, nullability, validity,
and `set_null()`. The current nonnullable `set_null()` contract is a no-op; null proxy assignment
to a nonnullable destination is rejected. Tests expect existing nonnullable rows to be valid.

## Database views

`database_tests` hosts database test groups in one executable. Current cases use the C++ namespace
`anime::tests::database::view` and CTest names `anime.tests.database.view.entry.<scenario>`.
Other database components can add sibling groups without creating another executable.

```powershell
cmake --build build --config Debug --target database_tests
ctest --test-dir build -C Debug -L '^database\.view$' --output-on-failure
ctest --test-dir build -C Debug -N -L database
.\build\Debug\database_tests.exe view entry get_field
.\build\Debug\database_tests.exe view entry add_many
.\build\Debug\database_tests.exe view entry save_reload
```

Debug arguments are `view entry <scenario>`; the executable requires all three arguments.
The first argument chooses the component, the second the row fixture, and the third the case.
See `src/tests/database/CMakeLists.txt` for the scenario list. With a single-configuration build,
omit `Debug` from the executable path. Each case runs independently with a ten-second CTest timeout.
Diagnostics print the operation and inputs before calling it, followed by expected and actual values
on failure. Persistence cases use temporary directories, never the repository's database files.

These are intended-behavior tests for the evolving DatabaseView. Unimplemented methods are expected
to fail; test registration does not mean that the database implementation is complete. Lookup-table
storage and external-reference policy remain outside the defined fixture contract.
## Backend checks

```powershell
ctest --test-dir build --output-on-failure
ctest --test-dir build -R 'entry_codec_test|library_codec_test|library_service_test|library_websocket_test' --output-on-failure
```

`entry_integration_test` also provides the `--library-service`, `--library-websocket`, and
`--field-validation` entry points, registered respectively as `library_service_test`,
`library_websocket_test`, and `field_validation_test`. Other registered targets cover authentication,
metadata, entry/library codecs, parser stress, and parser fuzzing. Build the corresponding targets
before running selected tests; an isolated columnar build does not build the service checks.

Use temporary files/directories for persistence acceptance checks. Do not start the application against
personal data merely to verify a build. Alpha additionally requires demonstrating the workflow through
a real client; passing storage or codec checks alone does not establish that acceptance criterion.

## Visual Studio generators

For a multi-configuration build, select Debug for both build and CTest:

```powershell
cmake --build build --config Debug --target columnar_test
ctest --test-dir build -C Debug -L columnar --output-on-failure
.\build\Debug\columnar_test.exe vector u8 append_rows
```

The Ninja examples above use a single-configuration Debug directory. Do not reuse a directory configured
with a different generator. Visual Studio's IDE configuration may put its build outside the repository;
use that configured build directory with CTest.
