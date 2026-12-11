#pragma once
#include "Models.hpp"
#include "Observer.hpp"
#include <map>
#include <mutex>
#include <fstream>
#include <stdexcept>
#include <optional>
#include <random>

// Singleton + Concrete Subject: MedicineStore
class MedicineStore : public Subject {
private:
    std::map<std::string, Medicine> medicines_;
    std::vector<std::weak_ptr<Observer>> observers_;
    mutable std::mutex mtx_;
    std::string storage_path_ = "medicines.json";

    MedicineStore() {
        loadFromFile();
        if (medicines_.empty()) {
            seedDefaults();
            saveToFile();
        }
    }

    void seedDefaults() {
        medicines_ = {
            {"Panadol",     {"Panadol",     10.0, "Pain reliever for headaches and fever.", 142}},
            {"Voltaren",    {"Voltaren",    15.0, "Anti-inflammatory for joint pain.",       87}},
            {"Catafast",    {"Catafast",    12.0, "Fast relief for dental pain.",            63}},
            {"Congestal",   {"Congestal",    8.0, "Relieves nasal congestion.",             201}},
            {"Omega3",      {"Omega3",      20.0, "Supplement for heart health.",            95}},
            {"Ibuprofen",   {"Ibuprofen",   22.0, "Reduces pain and swelling.",             134}},
            {"Amoxicillin", {"Amoxicillin", 18.0, "Antibiotic for bacterial infections.",    76}},
            {"Zyrtec",      {"Zyrtec",      25.0, "Antihistamine for allergies.",            44}},
            {"Metformin",   {"Metformin",   30.0, "Oral medication for type 2 diabetes.",   112}},
            {"Lipitor",     {"Lipitor",     45.0, "Statin used to lower cholesterol.",       68}}
        };
    }

    void saveToFile() const {
        json j = json::object();
        for (const auto& [name, med] : medicines_) {
            j[name] = {
                {"price", med.price},
                {"description", med.description},
                {"stock", med.stock}
            };
        }
        std::ofstream out(storage_path_);
        if (out.is_open()) out << j.dump(2);
    }

    void loadFromFile() {
        std::ifstream in(storage_path_);
        if (!in.is_open()) return;
        json j;
        in >> j;
        for (auto& [name, val] : j.items()) {
            medicines_[name] = Medicine{
                name,
                val.value("price", 0.0),
                val.value("description", ""),
                val.value("stock", 0)
            };
        }
    }

public:
    MedicineStore(const MedicineStore&) = delete;
    MedicineStore& operator=(const MedicineStore&) = delete;

    static MedicineStore& getInstance() {
        static MedicineStore instance;
        return instance;
    }

    // Subject interface
    void subscribe(std::shared_ptr<Observer> observer) override {
        std::lock_guard<std::mutex> lock(mtx_);
        observers_.push_back(observer);
    }

    void unsubscribe(std::shared_ptr<Observer> observer) override {
        std::lock_guard<std::mutex> lock(mtx_);
        observers_.erase(
            std::remove_if(observers_.begin(), observers_.end(),
                [&](const std::weak_ptr<Observer>& w) {
                    auto sp = w.lock();
                    return !sp || sp == observer;
                }),
            observers_.end()
        );
    }

    void notifyObservers(const StockEvent& event) override {
        std::vector<std::shared_ptr<Observer>> active;
        {
            std::lock_guard<std::mutex> lock(mtx_);
            for (auto it = observers_.begin(); it != observers_.end();) {
                if (auto sp = it->lock()) {
                    active.push_back(sp);
                    ++it;
                } else {
                    it = observers_.erase(it);
                }
            }
        }
        for (auto& obs : active) {
            obs->update(event);
        }
    }

    // Inventory Operations
    std::vector<Medicine> getMedicines() const {
        std::lock_guard<std::mutex> lock(mtx_);
        std::vector<Medicine> list;
        list.reserve(medicines_.size());
        for (const auto& [_, med] : medicines_) list.push_back(med);
        return list;
    }

    std::optional<Medicine> getMedicine(const std::string& name) const {
        std::lock_guard<std::mutex> lock(mtx_);
        auto it = medicines_.find(name);
        if (it == medicines_.end()) return std::nullopt;
        return it->second;
    }

    bool addMedicine(const std::string& name, double price, const std::string& description, int stock = 100) {
        StockEvent ev;
        {
            std::lock_guard<std::mutex> lock(mtx_);
            if (name.empty() || price < 0 || stock < 0 || medicines_.count(name)) return false;
            medicines_[name] = Medicine{name, price, description, stock};
            saveToFile();
            ev = {name, stock, price, "ADDED"};
        }
        notifyObservers(ev);
        return true;
    }

    bool removeMedicine(const std::string& name) {
        StockEvent ev;
        {
            std::lock_guard<std::mutex> lock(mtx_);
            if (!medicines_.erase(name)) return false;
            saveToFile();
            ev = {name, 0, 0.0, "REMOVED"};
        }
        notifyObservers(ev);
        return true;
    }

    bool updateMedicine(const std::string& name, std::optional<double> newPrice, std::optional<int> newStock) {
        StockEvent ev;
        {
            std::lock_guard<std::mutex> lock(mtx_);
            auto it = medicines_.find(name);
            if (it == medicines_.end()) return false;
            if (newPrice.has_value() && *newPrice >= 0) it->second.price = *newPrice;
            if (newStock.has_value() && *newStock >= 0) it->second.stock = *newStock;
            saveToFile();
            ev = {name, it->second.stock, it->second.price, "UPDATED"};
        }
        notifyObservers(ev);
        return true;
    }

    // Receiver methods used by CheckoutCommand
    bool reduceStock(const std::string& name, int qty) {
        StockEvent ev;
        {
            std::lock_guard<std::mutex> lock(mtx_);
            auto it = medicines_.find(name);
            if (it == medicines_.end() || qty <= 0 || it->second.stock < qty) return false;
            it->second.stock -= qty;
            saveToFile();
            ev = {name, it->second.stock, it->second.price, "DEDUCTED"};
        }
        notifyObservers(ev);
        return true;
    }

    void restoreStock(const std::string& name, int qty) {
        StockEvent ev;
        {
            std::lock_guard<std::mutex> lock(mtx_);
            auto it = medicines_.find(name);
            if (it == medicines_.end() || qty <= 0) return;
            it->second.stock += qty;
            saveToFile();
            ev = {name, it->second.stock, it->second.price, "RESTORED"};
        }
        notifyObservers(ev);
    }
};

// Singleton 2: SessionManager (User registry + Active auth sessions)
class SessionManager {
private:
    std::vector<PersonalInfo> customers_;
    std::map<std::string, std::string> pharmacist_credentials_;
    std::map<std::string, int> active_customer_tokens_;       // token -> acc_number
    std::map<std::string, std::string> active_pharma_tokens_; // token -> username
    mutable std::mutex mtx_;

    SessionManager() {
        loadCustomers();
        loadPharmacists();
    }

    std::string generateToken() const {
        static const char hex[] = "0123456789abcdef";
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution<> dist(0, 15);
        std::string token(32, '0');
        for (char& c : token) c = hex[dist(gen)];
        return token;
    }

    void loadCustomers() {
        std::ifstream in("customers.json");
        if (!in.is_open()) return;
        json j;
        in >> j;
        for (const auto& item : j) customers_.push_back(PersonalInfo::fromJson(item));
    }

    void saveCustomers() const {
        json arr = json::array();
        for (const auto& c : customers_) arr.push_back(c.toJson());
        std::ofstream out("customers.json");
        if (out.is_open()) out << arr.dump(2);
    }

    void loadPharmacists() {
        std::ifstream in("pharmacist_credentials.json");
        if (in.is_open()) {
            json j;
            in >> j;
            for (auto& [u, p] : j.items()) pharmacist_credentials_[u] = p.get<std::string>();
        }
        if (pharmacist_credentials_.empty()) {
            pharmacist_credentials_["admin"] = "1234";
        }
    }

public:
    SessionManager(const SessionManager&) = delete;
    SessionManager& operator=(const SessionManager&) = delete;

    static SessionManager& getInstance() {
        static SessionManager instance;
        return instance;
    }

    int registerCustomer(const std::string& name, const std::string& phone,
                         const std::string& password, const Location& loc) {
        std::lock_guard<std::mutex> lock(mtx_);
        if (name.empty() || phone.empty() || password.size() != 4 ||
            !std::all_of(password.begin(), password.end(), ::isdigit)) {
            throw std::invalid_argument("All fields required. Password must be exactly 4 digits.");
        }
        int next_id = 1001;
        for (const auto& c : customers_) {
            if (c.acc_number >= next_id) next_id = c.acc_number + 1;
        }
        customers_.push_back(PersonalInfo{name, password, next_id, phone, loc});
        saveCustomers();
        return next_id;
    }

    std::optional<std::pair<std::string, PersonalInfo>> loginCustomer(int acc_number, const std::string& password) {
        std::lock_guard<std::mutex> lock(mtx_);
        for (const auto& c : customers_) {
            if (c.acc_number == acc_number && c.password == password) {
                std::string token = generateToken();
                active_customer_tokens_[token] = acc_number;
                return std::make_pair(token, c);
            }
        }
        return std::nullopt;
    }

    std::optional<int> validateCustomerToken(const std::string& token) const {
        std::lock_guard<std::mutex> lock(mtx_);
        auto it = active_customer_tokens_.find(token);
        if (it == active_customer_tokens_.end()) return std::nullopt;
        return it->second;
    }

    void logoutCustomer(const std::string& token) {
        std::lock_guard<std::mutex> lock(mtx_);
        active_customer_tokens_.erase(token);
    }

    std::optional<std::string> loginPharmacist(const std::string& username, const std::string& password) {
        std::lock_guard<std::mutex> lock(mtx_);
        auto it = pharmacist_credentials_.find(username);
        if (it != pharmacist_credentials_.end() && it->second == password) {
            std::string token = generateToken();
            active_pharma_tokens_[token] = username;
            return token;
        }
        return std::nullopt;
    }

    bool validatePharmacistToken(const std::string& token) const {
        std::lock_guard<std::mutex> lock(mtx_);
        return active_pharma_tokens_.count(token) > 0;
    }

    void logoutPharmacist(const std::string& token) {
        std::lock_guard<std::mutex> lock(mtx_);
        active_pharma_tokens_.erase(token);
    }
};

// Singleton Client 1: Pharmacist (Section 5.2)
class Pharmacist {
public:
    bool addMedicine(const std::string& name, double price, const std::string& desc, int stock = 100) {
        return MedicineStore::getInstance().addMedicine(name, price, desc, stock);
    }
    bool removeMedicine(const std::string& name) {
        return MedicineStore::getInstance().removeMedicine(name);
    }
    bool updateMedicine(const std::string& name, std::optional<double> price, std::optional<int> stock) {
        return MedicineStore::getInstance().updateMedicine(name, price, stock);
    }
};