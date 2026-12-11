#pragma once
#include "Models.hpp"
#include <vector>
#include <memory>
#include <string>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <stdexcept>

// <<interface>> Component: PriceCalculator
class PriceCalculator {
public:
    virtual ~PriceCalculator() = default;
    virtual double getTotal() const = 0;
    virtual std::string getBreakdown() const = 0;
};

// Concrete Component & Command Receiver: Cart
class Cart : public PriceCalculator {
private:
    std::vector<CartItem> items_;

public:
    void addItem(const Medicine& item, int qty) {
        if (qty <= 0) throw std::invalid_argument("Quantity must be positive.");
        for (auto& existing : items_) {
            if (existing.name == item.name) {
                existing.qty += qty;
                existing.price = item.price;
                return;
            }
        }
        items_.push_back(CartItem{item.name, qty, item.price});
    }

    bool removeItem(const std::string& medicineName, int qty) {
        if (qty <= 0) return false;
        for (auto it = items_.begin(); it != items_.end(); ++it) {
            if (it->name == medicineName) {
                if (qty >= it->qty) {
                    items_.erase(it);
                } else {
                    it->qty -= qty;
                }
                return true;
            }
        }
        return false;
    }

    int getItemQuantity(const std::string& medicineName) const {
        for (const auto& item : items_) {
            if (item.name == medicineName) return item.qty;
        }
        return 0;
    }

    const std::vector<CartItem>& getItems() const { return items_; }
    void restoreItems(const std::vector<CartItem>& snapshot) { items_ = snapshot; }
    void clear() { items_.clear(); }
    bool isEmpty() const { return items_.empty(); }

    double getSubtotal() const {
        double sum = 0.0;
        for (const auto& item : items_) {
            sum += item.price * item.qty;
        }
        return sum;
    }

    double getTotal() const override {
        return getSubtotal();
    }

    std::string getBreakdown() const override {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(2) << "Subtotal: $" << getTotal();
        return oss.str();
    }
};

// <<abstract>> PriceDecorator
class PriceDecorator : public PriceCalculator {
protected:
    std::shared_ptr<PriceCalculator> inner_;

public:
    explicit PriceDecorator(std::shared_ptr<PriceCalculator> inner)
        : inner_(std::move(inner)) {
        if (!inner_) throw std::invalid_argument("Inner PriceCalculator cannot be null.");
    }

    double getTotal() const override {
        return inner_->getTotal();
    }

    std::string getBreakdown() const override {
        return inner_->getBreakdown();
    }
};

// Concrete Decorator 1: DiscountDecorator
class DiscountDecorator : public PriceDecorator {
private:
    double percentage_; // e.g., 10.0 for 10%
public:
    DiscountDecorator(std::shared_ptr<PriceCalculator> inner, double percentage)
        : PriceDecorator(std::move(inner)), percentage_(percentage) {
        if (percentage_ < 0.0 || percentage_ > 100.0) {
            throw std::invalid_argument("Discount percentage must be between 0 and 100.");
        }
    }

    double getTotal() const override {
        double base = inner_->getTotal();
        return base * (1.0 - percentage_ / 100.0);
    }

    std::string getBreakdown() const override {
        std::ostringstream oss;
        oss << inner_->getBreakdown() << " -> Discount (-"
            << std::fixed << std::setprecision(1) << percentage_ << "%): $"
            << std::setprecision(2) << getTotal();
        return oss.str();
    }
};

// Concrete Decorator 2: TaxDecorator (e.g., 14% VAT)
class TaxDecorator : public PriceDecorator {
private:
    double rate_; // e.g., 0.14 for 14%
public:
    TaxDecorator(std::shared_ptr<PriceCalculator> inner, double rate)
        : PriceDecorator(std::move(inner)), rate_(rate) {
        if (rate_ < 0.0) throw std::invalid_argument("Tax rate cannot be negative.");
    }

    double getTotal() const override {
        double base = inner_->getTotal();
        return base * (1.0 + rate_);
    }

    std::string getBreakdown() const override {
        std::ostringstream oss;
        oss << inner_->getBreakdown() << " -> Tax (+"
            << std::fixed << std::setprecision(1) << (rate_ * 100.0) << "%): $"
            << std::setprecision(2) << getTotal();
        return oss.str();
    }
};

// Concrete Decorator 3: DeliveryFeeDecorator (Section 3 & 4.5)
class DeliveryFeeDecorator : public PriceDecorator {
private:
    double fee_;
public:
    DeliveryFeeDecorator(std::shared_ptr<PriceCalculator> inner, double fee)
        : PriceDecorator(std::move(inner)), fee_(fee) {
        if (fee_ < 0.0) throw std::invalid_argument("Delivery fee cannot be negative.");
    }

    double getTotal() const override {
        double base = inner_->getTotal();
        return base > 0.0 ? base + fee_ : 0.0;
    }

    std::string getBreakdown() const override {
        std::ostringstream oss;
        oss << inner_->getBreakdown() << " -> Delivery (+$"
            << std::fixed << std::setprecision(2) << fee_ << "): $" << getTotal();
        return oss.str();
    }
};