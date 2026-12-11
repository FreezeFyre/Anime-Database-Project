#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>
#include <iterator>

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

		struct Iterator {
			using value_type = std::span<T>;
			using difference_type = std::ptrdiff_t;
			using iterator_concept = std::input_iterator_tag;

			Vector* reference = nullptr;
			size_t index = 0;
			Iterator() = default;
			Iterator(Vector& reference, size_t index) : reference(&reference), index(index) {}

			Iterator& operator++() {
				index++;
				return *this;
			}
			Iterator operator++(int) {
				Iterator temp = *this;
				++(*this);
				return temp;
			}
			bool operator==(const Iterator& other) const {
				return index == other.index && reference == other.reference;
			}

			std::span<T> operator*() const {
				size_t start = reference->offsets[index], end = reference->offsets[index + 1];
				return std::span<T>(reference->data.begin() + start, reference->data.begin() + end);
			}
		};
		Iterator begin() {
			return Iterator{*this,0};
		}
		Iterator end() {
			return Iterator{*this, offsets.size()-1};
		}
		struct ConstIterator {
			using value_type = std::span<const T>;
			using difference_type = std::ptrdiff_t;
			using iterator_concept = std::input_iterator_tag;

			const Vector* reference = nullptr;
			size_t index = 0;
			ConstIterator() = default;
			ConstIterator(const Vector& reference, size_t index) : reference(&reference), index(index) {}

			ConstIterator& operator++() {
				index++;
				return *this;
			}
			ConstIterator operator++(int) {
				ConstIterator temp = *this;
				++(*this);
				return temp;
			}
			bool operator==(const ConstIterator& other) const {
				return index == other.index && reference == other.reference;
			}

			std::span<const T> operator*() const {
				return reference->row_values(index);
			}
		};
		ConstIterator begin() const {
			return ConstIterator{*this, 0};
		}
		ConstIterator end() const {
			return ConstIterator{*this, offsets.size() - 1};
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
	static_assert(std::ranges::input_range<Vector<std::uint32_t>>);
	static_assert(std::ranges::input_range<const Vector<std::uint32_t>>);

	template <typename T> struct Scalar{
		explicit Scalar(bool nullable = false) {
			if (nullable) {
				validity.emplace();
			}
		}
		std::optional<std::vector<bool>> validity;
		std::vector<T> data;

		private: struct Proxy {
			Scalar& reference;
			size_t index;

			Proxy(Scalar& reference, size_t index) : reference(reference), index(index) {}

			Proxy& operator=(const T& value) {
				reference.data[index] = value;
				if (reference.validity) {
					(*reference.validity)[index] = true;
				}
				return *this;
			}
			Proxy& operator=(const Proxy& source) {
				const auto value = source.read();
				if (value) {
					return *this = *value;
				}
				if (!reference.validity) {
					throw std::invalid_argument("Cannot assign a null row to a nonnullable column.");
				}
				reference.set_null(index);
				return *this;
			}
			std::optional<T> read() const {
				return static_cast<const Scalar&>(reference)[index];
			}
			bool has_value() const {
				return reference.is_valid(index);
			}
		}; public:
		Proxy operator[](size_t index) {
			return Proxy{*this, index};
		}
		std::optional<T> operator[](size_t index) const {
			if (!is_valid(index)) {
				return std::nullopt;
			}
			return static_cast<T>(data[index]);
		}

		struct Iterator {
			using value_type = Proxy;
			using difference_type = std::ptrdiff_t;
			using iterator_concept = std::input_iterator_tag;

			Scalar* reference = nullptr;
			size_t index = 0;
			Iterator() = default;
			Iterator(Scalar& reference, size_t index) : reference(&reference), index(index) {}

			Iterator& operator++() {
				index++;
				return *this;
			}
			Iterator operator++(int) {
				Iterator temp = *this;
				++(*this);
				return temp;
			}
			bool operator==(const Iterator& other) const {
				return index == other.index && reference == other.reference;
			}

			Proxy operator*() const {
				return Proxy{*reference, index};
			}
		};
		Iterator begin() {
			return Iterator{*this, 0};
		}
		Iterator end() {
			return Iterator{*this, data.size()};
		}
		struct ConstIterator {
			using value_type = std::optional<T>;
			using difference_type = std::ptrdiff_t;
			using iterator_concept = std::input_iterator_tag;

			const Scalar* reference = nullptr;
			size_t index = 0;
			ConstIterator() = default;
			ConstIterator(const Scalar& reference, size_t index) : reference(&reference), index(index) {}

			ConstIterator& operator++() {
				index++;
				return *this;
			}
			ConstIterator operator++(int) {
				ConstIterator temp = *this;
				++(*this);
				return temp;
			}
			bool operator==(const ConstIterator& other) const {
				return index == other.index && reference == other.reference;
			}

			std::optional<T> operator*() const {
				return (*reference)[index];
			}
		};
		ConstIterator begin() const {
			return ConstIterator{*this, 0};
		}
		ConstIterator end() const {
			return ConstIterator{*this, data.size()};
		}






		bool is_nullable() const;
		bool is_valid(size_t rowIndex) const;

		std::optional<T> row_value(size_t rowIndex) const;
		size_t row_count() const;

		void reserve_rows(size_t capacity);

		void set_null(size_t rowIndex);
		void push_back(const T& value);
		inline void append_row(const T& value) {
			push_back(value);
		}
		void append_range(std::span<const T> values);

		void erase_row(size_t rowIndex);
		void erase_rows(std::span<const size_t> rows);
		void erase_rows(size_t firstRow, size_t lastRow);
	};

	template <typename T> struct Numeric : Scalar<T>{
		using Scalar<T>::Scalar;
	};
	template <typename T> struct Bitset : public Scalar<T> {
		using Scalar<T>::Scalar;
	};
	struct Bitmap : public Scalar<bool> {
		using Scalar<bool>::Scalar;
	};


	using Column = std::variant<Vector<std::uint8_t>,Vector<std::uint16_t>,Vector<std::uint32_t>,Vector<std::uint64_t>,Vector<char>, Numeric<std::uint8_t>, Numeric<std::uint16_t>, Numeric<std::uint32_t>, Numeric<std::uint64_t>, Bitset<std::uint8_t>, Bitset<std::uint16_t>, Bitset<std::uint32_t>, Bitset<std::uint64_t>, Bitset<std::array<std::uint64_t,2>>, Bitset<std::array<std::uint64_t,4>>, Bitmap>;

	Column construct(const FieldInfo& field);

	namespace helpers { // Need to add type saftey for cross typing
		template <typename T>
		void to_column(Vector<T>& column, const std::vector<T>& value) {
			column.append_row(value);
		}
		inline void to_column(Vector<char>& column, const std::string_view value) {
			column.append_row(value);
		}
		inline void to_column(Vector<char>& column, const std::string& value) {
			column.append_row(value);
		}
		template <typename T>
		void to_column(Scalar<T>& column, const T& value) {
			column.append_row(value);
		}
		template <typename T>
		void to_column(Numeric<T>& column, const T& value) {
			column.append_row(value);
		}
		template <typename T>
		void to_column(Bitset<T>& column, const T& value) {
			column.append_row(value);
		}
		inline void to_column(Bitmap& column, bool value) {
			column.append_row(value);
		}
		template <typename T, typename U>
		void to_column(T& column, const U& value) {
			throw std::runtime_error("Incompatible types and column.");
		}
	} // namespace helpers

} // namespace anime::storage::columnar


#include "columnar.tpp"
