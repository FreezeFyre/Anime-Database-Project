#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include "schema/field.hpp"

namespace anime::storage::columnar {

using anime::schema::FieldInfo;

	template <typename T> struct Vector {
		std::vector<std::uint32_t> offsets{0};
		std::vector<T> data;

		private: struct Proxy {
			Vector& reference;
			size_t index;
			Proxy(Vector& reference, size_t index) : reference(reference), index(index) {}
			Proxy& operator=(std::span<const T> values) {
				reference.set_row(index, values);
				return *this;
			}
		}; public:
		Proxy operator[](const size_t index) {
			return Proxy{*this,index};
		}
		std::span<const T> operator[](const size_t index) const {
			return row_values(index);
		}

		std::span<const T> row_values(size_t rowIndex) const;
		size_t row_count();

		void reserve_rows(size_t capacity);
		void reserve_elements(size_t capacity);
		
		void append_row(std::span<const T> values);
		void append_element(size_t rowIndex, const T& value);
		void append_elements(size_t rowIndex, std::span<const T> values);

		void set_row(size_t rowIndex, std::span<const T> values);

		void erase_row(size_t rowIndex);
		void erase_rows(std::span<const size_t> rows);
		void erase_rows(size_t firstRow, size_t lastRow);

		void erase_element(size_t rowIndex, size_t elementIndex);
		void erase_elements(size_t rowIndex, std::span<const size_t> elements);
		void erase_elements(size_t rowIndex, size_t firstElement, size_t lastElement);

		void remove_value(size_t rowIndex, const T& value);
		void remove_values(size_t rowIndex, std::span<const T> values);
	};
	template <typename T> struct Numeric {
		std::optional<std::vector<bool>> validity = std::nullopt;
		std::vector<T> data;

		private: struct Proxy {
			Numeric& reference;
			size_t index;

			Proxy(Numeric& reference, size_t index) : reference(reference), index(index) {}

			Proxy& operator=(const T& value) {
				reference.data[index] = value;
				if (reference.validity) {
					(*reference.validity)[index] = true;
				}
				return *this;
			}
			Proxy& operator=(const Proxy& source) {
				const bool sourceValid = !source.reference.validity || (*source.reference.validity)[source.index];
				if (!sourceValid) {
					if (!reference.validity) {
						throw std::invalid_argument("Cannot assign a null row to a nonnullable column.");
					}
					(*reference.validity)[index] = false;
					return *this;
				}

				return (*this = source.reference.data[source.index]);
			}
			operator T() const {
				return static_cast<const Numeric&>(reference)[index];
			}
		}; public:
		Proxy operator[](size_t index) {
			return Proxy{*this, index};
		}
		T operator[](size_t index) const {
			return (!validity || (*validity)[index]) ? data[index] : T{};
		}

		bool is_nullable() const;
		bool is_valid(size_t rowIndex) const;

		T row_value(size_t rowIndex);
		size_t row_count() const;

		void reserve_rows(size_t capacity);

		void set_null(size_t rowIndex);
		void push_back(const T& value);
		void append_range(std::span<const T> values);

		void erase_row(size_t rowIndex);
		void erase_rows(std::span<const size_t> rows);
		void erase_rows(size_t firstRow, size_t lastRow);
	};

	template <typename T> struct Bitset {
		std::optional<std::vector<bool>> validity;
		std::vector<T> data;

		private: struct Proxy {
			Bitset& reference;
			size_t index;

			Proxy(Bitset& reference, size_t index) : reference(reference), index(index) {}

			Proxy& operator=(const T& value) {
				reference.data[index] = value;
				if (reference.validity) {
					(*reference.validity)[index] = true;
				}
				return *this;
			}
			Proxy& operator=(const Proxy& source) {
				const bool sourceValid = !source.reference.validity || (*source.reference.validity)[source.index];
				if (!sourceValid) {
					if (!reference.validity) {
						throw std::invalid_argument("Cannot assign a null row to a nonnullable column.");
					}
					(*reference.validity)[index] = false;
					return *this;
				}

				return (*this = source.reference.data[source.index]);
			}
			operator T() const {
				return static_cast<const Bitset&>(reference)[index];
			}
		}; public:
		Proxy operator[](size_t index) {
			return Proxy{*this, index};
		}
		T operator[](size_t index) const {
			return (!validity || (*validity)[index]) ? data[index] : T{};
		}

		bool is_nullable() const;
		bool is_valid(size_t rowIndex) const;

		T row_values(size_t rowIndex);
		size_t row_count() const;

		void reserve_rows(size_t capacity);

		void set_null(size_t rowIndex);
		void push_back(const T& value);
		void append_range(std::span<const T> values);

		void erase_row(size_t rowIndex);
		void erase_rows(std::span<const size_t> rows);
		void erase_rows(size_t firstRow, size_t lastRow);
	};

	struct Bitmap {
		std::optional<std::vector<bool>> validity;
		std::vector<bool> data;

		private: struct Proxy {
			Bitmap& reference;
			size_t index;

			Proxy(Bitmap& reference, size_t index) : reference(reference), index(index) {}

			Proxy& operator=(const bool& value) {
				reference.data[index] = value;
				if (reference.validity) {
					(*reference.validity)[index] = true;
				}
				return *this;
			}
			Proxy& operator=(const Proxy& source) {
				const bool sourceValid = !source.reference.validity || (*source.reference.validity)[source.index];
				if (!sourceValid) {
					if (!reference.validity) {
						throw std::invalid_argument("Cannot assign a null row to a nonnullable column.");
					}
					(*reference.validity)[index] = false;
					return *this;
				}

				return (*this = source.reference.data[source.index]);
			}
			operator bool() const {
				return static_cast<const Bitmap&>(reference)[index];
			}
		}; public:
		Proxy operator[](size_t index) {
			return Proxy{*this, index};
		}
		bool operator[](size_t index) const {
			return (!validity || (*validity)[index]) ? data[index] : bool{};
		}

		bool is_nullable() const;
		bool is_valid(size_t rowIndex) const;

		bool row_values(size_t rowIndex);
		size_t row_count() const;

		void reserve_rows(size_t capacity);

		void set_null(size_t rowIndex);
		void push_back(bool value);
		void append_range(std::span<const bool> values);

		void erase_row(size_t rowIndex);
		void erase_rows(std::span<const size_t> rows);
		void erase_rows(size_t firstRow, size_t lastRow);
	};

	using Column = std::variant<Vector<std::uint8_t>,Vector<std::uint16_t>,Vector<std::uint32_t>,Vector<std::uint64_t>,Vector<char>, Numeric<std::uint8_t>, Numeric<std::uint16_t>, Numeric<std::uint32_t>, Numeric<std::uint64_t>, Bitset<std::uint8_t>, Bitset<std::uint16_t>, Bitset<std::uint32_t>, Bitset<std::uint64_t>, Bitset<std::array<std::uint64_t,2>>, Bitset<std::array<std::uint64_t,4>>, Bitmap>;

	Column construct(const FieldInfo& field);



} // namespace anime::storage::columnar


#include "columnar.tpp"
