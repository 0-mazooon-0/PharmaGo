#pragma once
#include "Models.hpp"
#include "Singleton.hpp"
#include <vector>
#include <string>
#include <algorithm>
#include <memory>
#include <cctype>

inline std::string toLower(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

// <<interface>> SortBehaviour
class SortBehaviour {
public:
    virtual ~SortBehaviour() = default;
    virtual std::vector<Medicine> sort(std::vector<Medicine> medicines) const = 0;
};

// Concrete Strategy 1: SortByName (A -> Z)
class SortByName : public SortBehaviour {
public:
    std::vector<Medicine> sort(std::vector<Medicine> medicines) const override {
        std::sort(medicines.begin(), medicines.end(),
                  [](const Medicine& a, const Medicine& b) {
                      return toLower(a.name) < toLower(b.name);
                  });
        return medicines;
    }
};

// Concrete Strategy 2: SortByPrice (Low -> High)
class SortByPrice : public SortBehaviour {
public:
    std::vector<Medicine> sort(std::vector<Medicine> medicines) const override {
        std::sort(medicines.begin(), medicines.end(),
                  [](const Medicine& a, const Medicine& b) {
                      if (a.price != b.price) return a.price < b.price;
                      return toLower(a.name) < toLower(b.name);
                  });
        return medicines;
    }
};

// Concrete Strategy 3: SortByKeywordDescription
class SortByKeywordDescription : public SortBehaviour {
private:
    std::string keyword_;
public:
    explicit SortByKeywordDescription(std::string keyword = "")
        : keyword_(std::move(keyword)) {}

    void setKeyword(const std::string& keyword) { keyword_ = keyword; }

    std::vector<Medicine> sort(std::vector<Medicine> medicines) const override {
        const std::string kw = toLower(keyword_);
        if (!kw.empty()) {
            medicines.erase(
                std::remove_if(medicines.begin(), medicines.end(),
                    [&](const Medicine& m) {
                        return toLower(m.description).find(kw) == std::string::npos;
                    }),
                medicines.end()
            );
        }
        std::sort(medicines.begin(), medicines.end(),
                  [](const Medicine& a, const Medicine& b) {
                      const std::string da = toLower(a.description);
                      const std::string db = toLower(b.description);
                      if (da != db) return da < db;
                      return toLower(a.name) < toLower(b.name);
                  });
        return medicines;
    }
};

// Context Class (HAS-A SortBehaviour) & Singleton Client (CustomerCatalog)
class MedicineCatalog {
private:
    std::unique_ptr<SortBehaviour> sort_method_;
    bool is_reversed_ = false;

public:
    MedicineCatalog() : sort_method_(std::make_unique<SortByName>()) {}

    void setSortMethod(std::unique_ptr<SortBehaviour> method) {
        if (method) sort_method_ = std::move(method);
    }

    void setReversed(bool reversed) { is_reversed_ = reversed; }
    void toggleReverse() { is_reversed_ = !is_reversed_; }

    std::vector<Medicine> browse(const std::string& name_filter = "") const {
        std::vector<Medicine> list = MedicineStore::getInstance().getMedicines();

        if (!name_filter.empty()) {
            const std::string nf = toLower(name_filter);
            list.erase(
                std::remove_if(list.begin(), list.end(),
                    [&](const Medicine& m) {
                        return toLower(m.name).find(nf) == std::string::npos;
                    }),
                list.end()
            );
        }

        if (sort_method_) {
            list = sort_method_->sort(std::move(list));
        }

        if (is_reversed_) {
            std::reverse(list.begin(), list.end());
        }
        return list;
    }
};