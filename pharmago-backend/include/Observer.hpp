#pragma once
#include "Models.hpp"
#include <vector>
#include <algorithm>
#include <memory>
#include <iostream>

// <<interface>> Observer
class Observer {
public:
    virtual ~Observer() = default;
    virtual void update(const StockEvent& event) = 0;
};

// <<interface>> Subject
class Subject {
public:
    virtual ~Subject() = default;
    virtual void subscribe(std::shared_ptr<Observer> observer) = 0;
    virtual void unsubscribe(std::shared_ptr<Observer> observer) = 0;
    virtual void notifyObservers(const StockEvent& event) = 0;
};

// Concrete Observer 1: CustomerMedicineView
class CustomerMedicineView : public Observer {
private:
    std::vector<StockEvent> feed_;
public:
    void update(const StockEvent& event) override {
        feed_.push_back(event);
        std::cout << "[CustomerMedicineView] Catalog synced: " << event.medicine_name
                  << " (" << event.action << ", stock=" << event.new_stock << ")\n";
    }
    const std::vector<StockEvent>& getFeed() const { return feed_; }
};

// Concrete Observer 2: PharmacistInventoryView (includes low-stock alerts)
class PharmacistInventoryView : public Observer {
private:
    int low_stock_threshold_;
    std::vector<std::string> low_stock_alerts_;
public:
    explicit PharmacistInventoryView(int threshold = 15)
        : low_stock_threshold_(threshold) {}

    void update(const StockEvent& event) override {
        if (event.action != "REMOVED" && event.new_stock <= low_stock_threshold_) {
            std::string alert = "LOW STOCK ALERT: " + event.medicine_name +
                                " has only " + std::to_string(event.new_stock) + " units left.";
            low_stock_alerts_.push_back(alert);
            std::cout << "[PharmacistInventoryView] " << alert << "\n";
        }
    }

    const std::vector<std::string>& getAlerts() const { return low_stock_alerts_; }
    void clearAlerts() { low_stock_alerts_.clear(); }
};

// Concrete Observer 3: CartView (flags stock drops affecting active customer carts)
class CartView : public Observer {
private:
    std::vector<std::string> warnings_;
public:
    void update(const StockEvent& event) override {
        if (event.action == "REMOVED" || event.new_stock == 0) {
            std::string msg = "Cart notice: '" + event.medicine_name + "' is no longer available.";
            warnings_.push_back(msg);
            std::cout << "[CartView] " << msg << "\n";
        }
    }

    const std::vector<std::string>& getWarnings() const { return warnings_; }
    void clearWarnings() { warnings_.clear(); }
};