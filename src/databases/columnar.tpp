#pragma once

#include "columnar.hpp"

#include <algorithm>
#include <cassert>
#include <ranges>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_set>

namespace anime::storage::columnar {
	template <typename T> std::span<const T> Vector<T>::row_values(size_t rowIndex) const {
		return std::span<const T>(data.begin() + offsets[rowIndex], data.begin() + offsets[rowIndex + 1]);
	}
	template <typename T> size_t Vector<T>::row_count() {
		return offsets.size() > 1 ? offsets.size() - 1 : 0;
	}
	template <typename T> void Vector<T>::reserve_rows(size_t capacity) {
		offsets.reserve(capacity + 1);
		data.reserve(capacity);
	}
	template <typename T> void Vector<T>::reserve_elements(size_t capacity) {
		data.reserve(capacity);
	}
	template <typename T> void Vector<T>::append_row(std::span<const T> values) {
		data.append_range(values);
		offsets.push_back(data.size());
	}
	template <typename T> void Vector<T>::append_element(size_t rowIndex, const T& value) {
		if (rowIndex >= offsets.size()-1) {throw std::out_of_range(" Row Index: " + std::to_string(rowIndex) + " is out of range. ");}
		auto pos = offsets[rowIndex + 1];
		std::ranges::for_each_n(offsets.begin()+rowIndex+1, offsets.size() - (rowIndex + 1), [&](auto& offset) {
			offset += 1;
		});
		if (pos >= data.size()) {
			data.push_back(value);
		} else 
		data.insert(data.begin()+offsets[rowIndex+1]-1, value);
	}
	template <typename T> void Vector<T>::append_elements(size_t rowIndex, std::span<const T> values) {
		std::ranges::for_each_n(offsets.begin()+rowIndex+1,offsets.size()-(rowIndex+1),[&](auto& offset) {
			offset += values.size();
		});
		if (offsets[rowIndex + 1] - values.size() > data.size()) {
			data.append_range(values);
		} else 
		data.insert_range(data.begin() + (offsets[rowIndex+1]-values.size()), values);
	}
	template <typename T> void Vector<T>::set_row(size_t rowIndex, std::span<const T> values) { // Needs work
		std::vector<T> buffer(values.begin(),values.end());
		auto width = (offsets[rowIndex + 1] - offsets[rowIndex]);
		for (size_t i = 0; i < width; i++) {
			if (buffer.size() <= 0) {
				erase_elements(rowIndex, i, width);
				break;
			}
			data[offsets[rowIndex] + i] = buffer[0];
			buffer.erase(buffer.begin());
		}
		if (buffer.size() > 0) {
			append_elements(rowIndex, buffer);
		}
	}
	template <typename T> void Vector<T>::erase_row(size_t rowIndex) {
		erase_rows(std::span{&rowIndex, 1});
	}
	template <typename T> void Vector<T>::erase_rows(std::span<const size_t> rows) { // Was Oddly Challenging
		std::unordered_set<size_t> targets(rows.begin(), rows.end());
		size_t writeRow = 0, writeElement=0,readRow = 0, readElement = 0;
		while (readRow < offsets.size()-1) {
			size_t start = offsets[readRow], end = offsets[readRow + 1];
			if (targets.contains(readRow)) {
				readRow++;
			} else {
				readElement = start;
				while (readElement < end) {
					data[writeElement] = data[readElement];
					writeElement++,readElement++;
				}
				offsets[writeRow+1] = writeElement;
				writeRow++, readRow++;
			}
		}
		data.resize(writeElement);
		offsets.resize(writeRow + 1);
	}
	template <typename T> void Vector<T>::erase_rows(size_t firstRow, size_t lastRow) {
		std::vector<size_t> rows = std::views::iota(firstRow, lastRow) | std::ranges::to<std::vector>();
		erase_rows(rows);
	}
	template <typename T> void Vector<T>::erase_element(size_t rowIndex, size_t elementIndex) {
		data.erase(data.begin() + offsets[rowIndex] + elementIndex);
		std::ranges::for_each_n(offsets.begin()+rowIndex+1, offsets.size() - (rowIndex + 1), [&](auto& offset) {
			offset--;
		});
	}
	template <typename T> void Vector<T>::erase_elements(size_t rowIndex, std::span<const size_t> elements) {
		auto width = offsets[rowIndex + 1] - offsets[rowIndex];
		if (elements.size() == 0 || elements.size() > width) {return;}
		std::unordered_set<size_t> targets = elements | std::views::transform([&](const auto& element) -> size_t {
			assert(element < width);
			return element+offsets[rowIndex];
		}) | std::ranges::to<std::unordered_set<size_t>>();

		size_t readElement = offsets[rowIndex], writeElement = offsets[rowIndex], removed = 0;
		while (readElement < data.size()) {
			if (targets.contains(readElement)) {
				readElement++, removed++;
			} else {
				data[writeElement] = data[readElement];
				readElement++, writeElement++;
			}
		}
		data.resize(data.size() - removed);
		std::ranges::for_each(offsets.begin() + rowIndex + 1, offsets.end(), [&](auto& offset) {
			offset -= removed;
		});

	}
	template <typename T> void Vector<T>::erase_elements(size_t rowIndex, size_t firstElement, size_t lastElement) {
		auto width = lastElement - firstElement;
		data.erase(data.begin() + offsets[rowIndex] + firstElement, data.begin() + offsets[rowIndex] + lastElement);
		std::ranges::for_each_n(offsets.begin()+rowIndex+1, offsets.size() - (rowIndex + 1), [&](auto& offset) {
			offset -= width;
		});
	}
	template <typename T> void Vector<T>::remove_value(size_t rowIndex, const T& value) {
		std::span<T> elements(data.begin() + offsets[rowIndex], data.begin() + offsets[rowIndex + 1]);
		std::vector<size_t> positions =
			elements | std::views::enumerate | std::views::filter([&](const auto& pair) {
			const auto& [i, element] = pair;
			return element == value;
		}) | std::views::transform([&](const auto& pair) { return std::get<0>(pair);
		}) | std::ranges::to<std::vector<size_t>>();
		erase_elements(rowIndex, positions);
	}
	template <typename T> void Vector<T>::remove_values(size_t rowIndex, std::span<const T> values) {
		for (const auto& value : values) {
			remove_value(rowIndex, value);
		}
	}


	template <typename T> bool Numeric<T>::is_nullable() const {
		return validity.has_value();
	}
	template <typename T> bool Numeric<T>::is_valid(size_t rowIndex) const {
		if (validity) {
			return (*validity)[rowIndex];
		}
		return true;
	}
	template <typename T> T Numeric<T>::row_value(size_t rowIndex) {
		if (validity) {
			return (*validity)[rowIndex] ? data[rowIndex] : T{};
		}
		return data[rowIndex];
	}
	template <typename T> size_t Numeric<T>::row_count() const{
		return data.size();
	}
	template <typename T> void Numeric<T>::reserve_rows(size_t capacity) {
		if (validity) {
			validity->reserve(capacity);
		}
		data.reserve(capacity);
	}
	template <typename T> void Numeric<T>::set_null(size_t rowIndex) {
		if (validity) {
			(*validity)[rowIndex] = false;
		}
	}
	template <typename T> void Numeric<T>::push_back(const T& value) {
		if (validity) {
			validity->push_back(true);
			data.push_back(value);
		} else
			data.push_back(value);
	}
	template <typename T> void Numeric<T>::append_range(std::span<const T> values) {
		if (validity) {
			std::vector<bool> valid(values.size(), true);
			validity->append_range(valid);
			data.append_range(values);
		} else
			data.append_range(values);
	}
	template <typename T> void Numeric<T>::erase_row(size_t rowIndex) {
		if (validity) {
			validity->erase(validity->begin()+rowIndex);
		}
		data.erase(data.begin()+rowIndex);
	}
	template <typename T> void Numeric<T>::erase_rows(std::span<const size_t> rows) {
		const std::unordered_set<size_t> targets(rows.begin(), rows.end());
		
		size_t readRow = 0, writeRow = 0;
		while (readRow < data.size()) {
			if (targets.contains(readRow)) {
				readRow++;
			} else {
				data[writeRow] = data[readRow];
				if (validity) {
					(*validity)[writeRow] = (*validity)[readRow];
				}
				readRow++, writeRow++;
			}
		}
		data.resize(writeRow);
		if (validity) {
			validity->resize(writeRow);
		}
	}
	template <typename T> void Numeric<T>::erase_rows(size_t firstRow, size_t lastRow) {
		data.erase(data.begin() + firstRow, data.begin() + lastRow);
		if (validity) 
			validity->erase(validity->begin() + firstRow, validity->begin() + lastRow);
	}


	template <typename T> bool Bitset<T>::is_nullable() const {
		return validity.has_value();
	}
	template <typename T> bool Bitset<T>::is_valid(size_t rowIndex) const {
		if (validity) {
			return (*validity)[rowIndex];
		}
		return true;
	}
	template <typename T> T Bitset<T>::row_values(size_t rowIndex) {
		if (validity) {
			return (*validity)[rowIndex] ? data[rowIndex] : T{};
		}
		return data[rowIndex];
	}
	template <typename T> size_t Bitset<T>::row_count() const {
		return data.size();
	}
	template <typename T> void Bitset<T>::reserve_rows(size_t capacity) {
		if (validity) {
			validity->reserve(capacity);
		}
		data.reserve(capacity);
	}
	template <typename T> void Bitset<T>::set_null(size_t rowIndex) {
		if (validity) {
			(*validity)[rowIndex] = false;
		}
	}
	template <typename T> void Bitset<T>::push_back(const T& value) {
		if (validity) {
			validity->push_back(true);
			data.push_back(value);
		} else
			data.push_back(value);
	}
	template <typename T> void Bitset<T>::append_range(std::span<const T> values) {
		if (validity) {
			std::vector<bool> valid(values.size(), true);
			validity->append_range(valid);
			data.append_range(values);
		} else
			data.append_range(values);
	}
	template <typename T> void Bitset<T>::erase_row(size_t rowIndex) {
		if (validity) {
			validity->erase(validity->begin() + rowIndex);
		}
		data.erase(data.begin() + rowIndex);
	}
	template <typename T> void Bitset<T>::erase_rows(std::span<const size_t> rows) {
		const std::unordered_set<size_t> targets(rows.begin(), rows.end());

		size_t readRow = 0, writeRow = 0;
		while (readRow < data.size()) {
			if (targets.contains(readRow)) {
				readRow++;
			} else {
				data[writeRow] = data[readRow];
				if (validity) {
					(*validity)[writeRow] = (*validity)[readRow];
				}
				readRow++, writeRow++;
			}
		}
		data.resize(writeRow);
		if (validity) {
			validity->resize(writeRow);
		}
	}
	template <typename T> void Bitset<T>::erase_rows(size_t firstRow, size_t lastRow) {
		data.erase(data.begin() + firstRow, data.begin() + lastRow);
		if (validity)
			validity->erase(validity->begin() + firstRow, validity->begin() + lastRow);
	}


	inline bool Bitmap::is_nullable() const {
		return validity.has_value();
	}
	inline bool Bitmap::is_valid(size_t rowIndex) const {
		if (validity) {
			return (*validity)[rowIndex];
		}
		return true;
	}
	inline bool Bitmap::row_values(size_t rowIndex) {
		if (validity) {
			return (*validity)[rowIndex] ? data[rowIndex] : bool{};
		}
		return data[rowIndex];
	}
	inline size_t Bitmap::row_count() const {
		return data.size();
	}
	inline void Bitmap::reserve_rows(size_t capacity) {
		if (validity) {
			validity->reserve(capacity);
		}
		data.reserve(capacity);
	}
	inline void Bitmap::set_null(size_t rowIndex) {
		if (validity) {
			(*validity)[rowIndex] = false;
		}
	}
	inline void Bitmap::push_back(bool value) {
		if (validity) {
			validity->push_back(true);
			data.push_back(value);
		} else
			data.push_back(value);
	}
	inline void Bitmap::append_range(std::span<const bool> values) {
		if (validity) {
			std::vector<bool> valid(values.size(), true);
			validity->append_range(valid);
			data.append_range(values);
		} else
			data.append_range(values);
	}
	inline void Bitmap::erase_row(size_t rowIndex) {
		if (validity) {
			validity->erase(validity->begin() + rowIndex);
		}
		data.erase(data.begin() + rowIndex);
	}
	inline void Bitmap::erase_rows(std::span<const size_t> rows) {
		const std::unordered_set<size_t> targets(rows.begin(), rows.end());

		size_t readRow = 0, writeRow = 0;
		while (readRow < data.size()) {
			if (targets.contains(readRow)) {
				readRow++;
			} else {
				data[writeRow] = data[readRow];
				if (validity) {
					(*validity)[writeRow] = (*validity)[readRow];
				}
				readRow++, writeRow++;
			}
		}
		data.resize(writeRow);
		if (validity) {
			validity->resize(writeRow);
		}
	}
	inline void Bitmap::erase_rows(size_t firstRow, size_t lastRow) {
		data.erase(data.begin() + firstRow, data.begin() + lastRow);
		if (validity)
			validity->erase(validity->begin() + firstRow, validity->begin() + lastRow);
	}


} // namespace anime::storage::columnar
