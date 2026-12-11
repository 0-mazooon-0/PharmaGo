#pragma once
#include "Models.hpp"
#include "Singleton.hpp"
#include "Decorator.hpp"
#include <vector>
#include <memory>
#include <fstream>
#include <ctime>
#include <sstream>
#include <iomanip>
#include <stdexcept>

// Receiver 3: OrderHistory
class OrderHistory {
private:
    std::vector<Order> orders_;
    std::string file_path_ = "orders.json";

    void saveToFile() const {
        json arr = json::array();
        for (const auto& o : orders_) arr.push_back(o.toJson());
        std::ofstream out(file_path_);
        if (out.is_open()) out << arr.dump(2);
    }

    void loadFromFile() {
        std::ifstream in(file_path_);
        if (!in.is_open()) return;
        json arr;
        in >> arr;
        for (const auto& j : arr) {
            Order o;
            o.order_id = j.value("order_id", "");
            o.acc_number = j.value("acc_number", 0);
            o.date = j.value("date", "");
            o.subtotal = j.value("subtotal", 0.0);
            o.total = j.value("total", 0.0);
            if (j.contains("items")) {
                for (const auto& it : j["items"]) {
                    o.items.push_back(CartItem{
                        it.value("name", ""),
                        it.value("qty", 0),
                        it.value("price", 0.0)
                    });
                }
            }
            orders_.push_back(o);
        }
    }

public:
    OrderHistory() { loadFromFile(); }

    void saveOrder(const Order& order) {
        orders_.insert(orders_.begin(), order);
        saveToFile();
    }

    bool removeOrder(const std::string& orderId) {
        auto it = std::remove_if(orders_.begin(), orders_.end(),
                                 [&](const Order& o) { return o.order_id == orderId; });
        if (it == orders_.end()) return false;
        orders_.erase(it, orders_.end());
        saveToFile();
        return true;
    }

    std::vector<Order> getOrdersForCustomer(int acc_number) const {
        std::vector<Order> result;
        for (const auto& o : orders_) {
            if (o.acc_number == acc_number) result.push_back(o);
        }
        return result;
    }
};

// <<interface>> Command
class Command {
public:
    virtual ~Command() = default;
    virtual void execute() = 0;
    virtual void undo() = 0;
    virtual std::string name() const = 0;
};

// Concrete Command 1: AddToCartCommand
class AddToCartCommand : public Command {
private:
    std::shared_ptr<Cart> cart_;
    Medicine item_;
    int qty_;

public:
    AddToCartCommand(std::shared_ptr<Cart> cart, Medicine item, int qty)
        : cart_(std::move(cart)), item_(std::move(item)), qty_(qty) {}

    void execute() override {
        auto currentMed = MedicineStore::getInstance().getMedicine(item_.name);
        if (!currentMed.has_value()) {
            throw std::runtime_error("Medicine not found: " + item_.name);
        }
        int alreadyInCart = cart_->getItemQuantity(item_.name);
        if (currentMed->stock < alreadyInCart + qty_) {
            throw std::runtime_error("Insufficient stock for " + item_.name +
                                     " (available: " + std::to_string(currentMed->stock) + ")");
        }
        cart_->addItem(*currentMed, qty_);
    }

    void undo() override {
        cart_->removeItem(item_.name, qty_);
    }

    std::string name() const override { return "AddToCart(" + item_.name + ")"; }
};

// Concrete Command 2: RemoveFromCartCommand
class RemoveFromCartCommand : public Command {
private:
    std::shared_ptr<Cart> cart_;
    std::string medicine_name_;
    int qty_;
    Medicine restored_med_;
    int actual_removed_ = 0;

public:
    RemoveFromCartCommand(std::shared_ptr<Cart> cart, std::string medicine_name, int qty)
        : cart_(std::move(cart)), medicine_name_(std::move(medicine_name)), qty_(qty) {}

    void execute() override {
        int existingQty = cart_->getItemQuantity(medicine_name_);
        if (existingQty <= 0) {
            throw std::runtime_error("Item not in cart: " + medicine_name_);
        }
        actual_removed_ = std::min(existingQty, qty_);
        auto medOpt = MedicineStore::getInstance().getMedicine(medicine_name_);
        restored_med_ = medOpt.value_or(Medicine{medicine_name_, 0.0, "", 0});
        for (const auto& ci : cart_->getItems()) {
            if (ci.name == medicine_name_) restored_med_.price = ci.price;
        }
        cart_->removeItem(medicine_name_, actual_removed_);
    }

    void undo() override {
        if (actual_removed_ > 0) {
            cart_->addItem(restored_med_, actual_removed_);
        }
    }

    std::string name() const override { return "RemoveFromCart(" + medicine_name_ + ")"; }
};

// Concrete Command 3: CheckoutCommand (with atomic rollback)
class CheckoutCommand : public Command {
private:
    std::shared_ptr<Cart> cart_;
    std::shared_ptr<OrderHistory> order_history_;
    int acc_number_;
    double final_total_;
    std::vector<CartItem> snapshot_items_;
    std::string generated_order_id_;

    static std::string currentTimestamp() {
        std::time_t now = std::time(nullptr);
        std::tm tm_buf{};
#if defined(_WIN32)
        localtime_s(&tm_buf, &now);
#else
        localtime_r(&now, &tm_buf);
#endif
        std::ostringstream oss;
        oss << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S");
        return oss.str();
    }

public:
    CheckoutCommand(std::shared_ptr<Cart> cart,
                    std::shared_ptr<OrderHistory> order_history,
                    int acc_number,
                    double final_total)
        : cart_(std::move(cart)),
          order_history_(std::move(order_history)),
          acc_number_(acc_number),
          final_total_(final_total) {}

    void execute() override {
        if (cart_->isEmpty()) {
            throw std::runtime_error("Cannot checkout an empty cart.");
        }

        snapshot_items_ = cart_->getItems();
        auto& store = MedicineStore::getInstance();

        // Phase 1: Validate all stock before mutating
        for (const auto& item : snapshot_items_) {
            auto med = store.getMedicine(item.name);
            if (!med.has_value() || med->stock < item.qty) {
                throw std::runtime_error("Stock unavailable during checkout for: " + item.name);
            }
        }

        // Phase 2: Deduct stock with atomic rollback if a concurrent order depletes an item
        std::vector<CartItem> deducted;
        for (const auto& item : snapshot_items_) {
            if (!store.reduceStock(item.name, item.qty)) {
                for (const auto& d : deducted) {
                    store.restoreStock(d.name, d.qty);
                }
                throw std::runtime_error("Concurrent stock conflict on: " + item.name + ". Rolled back.");
            }
            deducted.push_back(item);
        }

        // Phase 3: Save order and clear cart
        generated_order_id_ = "ORD-" + std::to_string(std::time(nullptr)) + "-" + std::to_string(acc_number_);
        Order order{
            generated_order_id_,
            acc_number_,
            currentTimestamp(),
            cart_->getSubtotal(),
            final_total_,
            snapshot_items_
        };
        order_history_->saveOrder(order);
        cart_->clear();
    }

    void undo() override {
        auto& store = MedicineStore::getInstance();
        for (const auto& item : snapshot_items_) {
            store.restoreStock(item.name, item.qty);
        }
        if (!generated_order_id_.empty()) {
            order_history_->removeOrder(generated_order_id_);
        }
        cart_->restoreItems(snapshot_items_);
    }

    std::string getOrderId() const { return generated_order_id_; }
    std::string name() const override { return "Checkout(" + generated_order_id_ + ")"; }
};

// <<Invoker>> CommandHistory
class CommandHistory {
private:
    std::vector<std::unique_ptr<Command>> executed_;

public:
    void run(std::unique_ptr<Command> cmd) {
        cmd->execute();
        executed_.push_back(std::move(cmd));
    }

    bool undoLast() {
        if (executed_.empty()) return false;
        executed_.back()->undo();
        executed_.pop_back();
        return true;
    }

    size_t size() const { return executed_.size(); }
};

// <<Client>> ShoppingController (also serves as CartService in Section 5.2)
class ShoppingController {
private:
    int acc_number_;
    std::shared_ptr<Cart> cart_;
    std::shared_ptr<OrderHistory> order_history_;
    CommandHistory history_;

public:
    ShoppingController(int acc_number, std::shared_ptr<OrderHistory> order_history)
        : acc_number_(acc_number),
          cart_(std::make_shared<Cart>()),
          order_history_(std::move(order_history)) {}

    void onAddItem(const std::string& medicineName, int qty = 1) {
        auto medOpt = MedicineStore::getInstance().getMedicine(medicineName);
        if (!medOpt.has_value()) {
            throw std::runtime_error("Medicine does not exist: " + medicineName);
        }
        history_.run(std::make_unique<AddToCartCommand>(cart_, *medOpt, qty));
    }

    void onRemoveItem(const std::string& medicineName, int qty = 1) {
        history_.run(std::make_unique<RemoveFromCartCommand>(cart_, medicineName, qty));
    }

    std::shared_ptr<PriceCalculator> buildPricedCart(double discountPct = 0.0,
                                                     double taxRate = 0.14,
                                                     double deliveryFee = 20.0) const {
        std::shared_ptr<PriceCalculator> calc = cart_;
        if (discountPct > 0.0) {
            calc = std::make_shared<DiscountDecorator>(calc, discountPct);
        }
        if (taxRate > 0.0) {
            calc = std::make_shared<TaxDecorator>(calc, taxRate);
        }
        if (deliveryFee > 0.0) {
            calc = std::make_shared<DeliveryFeeDecorator>(calc, deliveryFee);
        }
        return calc;
    }

    std::string onCheckout(double discountPct = 0.0, double taxRate = 0.14, double deliveryFee = 20.0) {
        auto calculator = buildPricedCart(discountPct, taxRate, deliveryFee);
        double finalTotal = calculator->getTotal();
        auto cmd = std::make_unique<CheckoutCommand>(cart_, order_history_, acc_number_, finalTotal);
        std::string orderId;
        cmd->execute();
        orderId = cmd->getOrderId();
        // Store in history so even checkout can be rolled back/undone
        struct PreExecutedWrapper : public Command {
            std::unique_ptr<CheckoutCommand> inner;
            explicit PreExecutedWrapper(std::unique_ptr<CheckoutCommand> c) : inner(std::move(c)) {}
            void execute() override {}
            void undo() override { inner->undo(); }
            std::string name() const override { return inner->name(); }
        };
        history_.run(std::make_unique<PreExecutedWrapper>(std::move(cmd)));
        return orderId;
    }

    bool onUndo() {
        return history_.undoLast();
    }

    std::shared_ptr<Cart> getCart() const { return cart_; }
};