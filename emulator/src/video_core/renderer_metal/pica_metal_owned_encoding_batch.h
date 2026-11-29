// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <vector>
#include <utility>
namespace Cara {
// Producer-owned immutable snapshots. Host batching never changes guest work.
template<class T, std::size_t Limit> class MetalOwnedEncodingBatch {
public:
    static_assert(Limit>0);
    explicit MetalOwnedEncodingBatch(std::size_t budget):budget_(budget) {}
    bool Empty() const { return items_.empty(); }
    bool Full() const { return items_.size()==Limit; }
    std::size_t Bytes() const { return bytes_; }
    bool FitsEmpty(std::size_t bytes) const { return bytes<=budget_; }
    bool Fits(std::size_t bytes) const { return !Full() && bytes<=budget_-bytes_; }
    void Append(const T& value,std::size_t bytes) {
        if(!Fits(bytes)) throw std::length_error("Metal encoding batch capacity exceeded");
        if(items_.empty()) items_.reserve(Limit);
        items_.push_back(value);bytes_+=bytes;
    }
    void Append(T&& value,std::size_t bytes) {
        if(!Fits(bytes)) throw std::length_error("Metal encoding batch capacity exceeded");
        if(items_.empty()) items_.reserve(Limit);
        items_.push_back(std::move(value));bytes_+=bytes;
    }
    std::shared_ptr<const std::vector<T>> Take() {
        auto result=std::make_shared<const std::vector<T>>(std::move(items_));
        items_=std::vector<T>{};bytes_=0;return result;
    }
    void Clear() { items_.clear();bytes_=0; }
private:
    const std::size_t budget_;
    std::size_t bytes_=0;
    std::vector<T> items_;
};
} // namespace Cara
